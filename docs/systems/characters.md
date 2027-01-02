# Characters

[Architecture overview](../ARCHITECTURE.md)

- 2026-12-16 — Visible pedestrians with spring bones keep cloth and hair simulation
  through the two cheaper walking poses up to 26 m (`sway::simulate_visible`).
  Full-detail poses keep their previous rule. The normal 0.35 s blend handles
  the transition back to skinning. See `tests/test_sway.cpp`.

## Hits on fallen bodies

`corpse_bolt_hits` uses the last visible pose for the hit location and maps the struck bone to a physical ragdoll part. Before the first pose it uses the physical capsules. Once the person is dead, follow-up hits cut ragged openings in the visible material. A shot within 4.5 cm of an existing channel on the same bone enlarges it. The original three wound slots stay in place and fallen characters use six more at the end of the skin palette. The live save keeps the old three-slot prefix and adds the new slots and head damage after the optional cabin scorch value.

A close heavy hit or three lighter hits to the head after death trigger a single burst. The renderer removes the accessories and compresses the original surface into a cap at the collar. The ray-traced proxy uses the same pose. Later shots skip that capsule. The solver retains its joint chain for stability. Smaller wound openings are a surface effect and do not cut individual holes in the physics or shadow mesh.

`VIBE_TEST_HIT_BURST=430,6,2,0` fires six ordinary rounds toward the head of each fallen body. The last two values select the ragdoll part and heavy ammunition. The default part is the torso. Run the `[bodyhit]` and `[ragdoll]` tests for thresholds and capsule checks.

## Pedestrian faces and fabrics

The street has 28 base identities, 39 identity and outfit pairings, and 55 weighted
choices including different fabrics and colours. Five shirts were draped for
specific bodies in `tools/character/garments/wardrobe.json`. Etta and the
`woman` build use short sleeves. Ilse, Lukas and Marta have rolled sleeves.
Each has three mesh levels and uses an existing plain cloth tile. Keep the
original bodies in the cast. The street uses the fitted shirts on the two
builds whose loose top can fold through the waist.

- In `assets/people_mh/wear.txt`, append `fabric name r g b` to an outfit
  with a tintable top. The three numbers are the second dye in linear RGB.
  Use `breton` and `alpine` for stripes matched at the sides. Use `check`,
  `flannel`, `oxford` and `blossom` for patterns that follow the cut panels.
  The shader filters narrow lines over the pixel footprint and keeps the
  original trim mask. Shop and work uniforms keep their own markings.
- `mhp::parse_wear` builds cumulative weights per context and sex, and per
  identity for the walk home. Lookup keeps file order and the original
  units of 1/64. A beach guest prefers their own street or bar clothes.
  If neither exists, the usual street fallback can still change the base head.
- `mhp::portrait` derives jaw, cheek, nose, pigment and hair variation
  from the person key independently of the clothing draw. Only a selected
  wardrobe row supplies a portrait. Player bodies and named roles keep their
  original features. In the six existing look rows, L0.rgb holds shape, L1.a
  warmth plus one, L2.a the fabric number, L4.a the positive vertex scale
  or a negative kit flag, and L5 the accent RGB and freckle amount.
- `cube_skin.vert` evaluates the offset from the original mesh position
  and adds it to both motion samples alongside facial animation. The same
  volumes reach beard cards and teeth. The coarser shadow model keeps
  the base head as it does for talking. `people.glsl` anchors freckles to
  the face UVs and keeps pigmentation consistent on the neck and hands.

Run `--tests=mhpeople` for portrait stability, outfit selection, missing
meshes and coverage across distances. Use `VIBE_LOG_CAST=2` and
`VIBE_NPC_CAM_AT` to inspect individual residents in motion.

**Living skin** (2026-12-23). `people.glsl living_skin` lays blood and oil over the even skin pictures: redder nose, cheeks, ears and chin, cooler under the eyes, blotches of a centimetre or two everywhere, a smoother forehead and nose. It goes by the rest pose, so it moves with the skin, and it is weaker on dark skin and gone far off.

## Eye contact in third person

`compute_frame_view` stores the player's interpolated eye position in `player_eye_drawn_`
before switching to the shoulder camera. Use that position for glances, greetings, guard
attention and multiplayer eye contact. Measure distance from the observer to the same
position. Moving the camera alone must leave the target and its priority unchanged.
Conversations keep their own smoothed eye targets. Visibility and animation detail still
depend on the camera. The explicit `VIBE_TEST_LOOK_CAM` override remains available for
face captures. See `people/eye_contact.h` and `tests/anim/test_look_split.cpp`.

## People who look like people; what people carry (2026-11-27)

**Everybody is somebody.** Until now every person the NPC engine showed was the one soldier.
- **Built** by `tools/character/make_people.py` (Blender + MPFB, run on `soldier.blend` from make_soldier.py; replaces export_fp.py, which now only points to it): `blender -b <mh_out>/soldier.blend --python tools/character/make_people.py -- <mh_assets> assets/character` (about 20 s). It writes the player's soldier as before (`soldier_fp*`, `soldier_head*`) and, on the SAME skeleton, outfits (`people_body_{fatigues,tee,civil,work,jacket}*`: the camouflage jacket with the sleeves rolled and bare hands; an olive T-shirt over camouflage trousers; T-shirt and jeans; overalls; a field jacket in plain colours - each with only its own masks hiding the skin), seven more faces (`people_head_1..7*`: whole other MakeHuman people - age, origin, build, face targets - whose heads are put on the soldier: the vertices that follow the head take the other's places, the neck keeps the soldier's, so every head fits every collar; eyes, brows and hair fitted to that face), hair cards for four of them (`people_hair_*`), the helmet and a cap apart (`people_helmet*`, `people_cap`). 58 files, 19.9 MB on disk (16.4 MB of meshes on the GPU); one skeleton, one animation set, one 4096 atlas (`soldier_atlas.jpg` + its alpha `soldier_atlas_alpha.png`: hair and brow coverage, where the iris is).
- **Regions**: each vertex's u carries a region in its whole part (u = region * 4 + u): plain, skin, camouflage, top, bottom, hair card, brow, eye, gear, shoes. Skin, the garments to be tinted, hair and the iris are stored normalised (a linear 0.5 is the tile's mean). A mask in the skin's own texture space (scalp, beard, moustache) is made from the soldier's head (`build_mask`).
- **Who looks how** (`player_body.cpp` "PEOPLE", `people_look`): from the person's number (NPC agent and its look byte: the same on every machine) and how the NPC engine dresses them (`npc::Dress` in bits 4..6 of `View::look`, from the role: `npc.cpp dressed`): the runners soldiers in full kit with helmets; the crew technicians (overalls, some fatigues, caps); the office people jackets, T-shirts, some fatigues; the station's people civilians and now and then a soldier off duty. The face, then a skin tone in the range of that origin (fair to very dark, a little warmer or cooler), the older skin's texture for the older faces, hair colour from the skin (black, browns, blond, red; grey with age), soldiers shaved, buzzed or cropped and at most stubble, civilians fuller hair (cards where there is no headgear), a beard or a moustache now and then, eye colour, garment colours from palettes, the unit's shade a little faded or darker, 3.5 % taller or shorter and up to 5 % broader. The colours go to the GPU as a LOOK BLOCK: six rows after the 62 bones in the character's region of the bone palette (binding 33, now also read by the fragment shader; `vTexParams.z` = the first row).
- **Shading** (`shaders/people.glsl`, used by cube.frag's skinned branch): skin = the detail of the texture x the person's tone, hair and beard painted where the mask says (texel noise: strands, stubble, the dark roots of a shaved head), rougher in the cavities; G-buffer material 4. Hair cards and brows: coverage dithered (the temporal filter makes it soft); hair is material 9. Eyes: roughness 0.06 (a wet highlight), the iris recoloured. `deferred_lighting.frag` "PEOPLE": skin has two specular lobes (0.85 at 0.75x the roughness, 0.15 at 1.3x, F0 0.028) and a diffuse that wraps past the terminator, red furthest; hair a Kajiya-Kay highlight with two shifted lobes (white, and one coloured by the hair), the strands taken to run down the head. 9 passes `rr_guides.comp` and the deferred pass as a lit material.
- **Light under the skin** (`skin_blur.cpp`, `shaders/skin_blur.frag`): as the reference game, a separable blur of the lit picture over material-4 pixels only, after the deferred pass: across into the staging colour, down back into the scene colour; 12 taps a side, the width 9 mm at that depth (red sigma half of it, green a quarter, blue a seventh), held to the surface by the depth (1.2 cm), done on light / albedo so pores stay sharp. Only while a body is drawn within 25 m. Hooks: `VIBE_NO_SKIN_BLUR=1`, `VIBE_SKIN_BLUR_MM=<mm>`.
- **Close up: hair, eyes, clothes (2026-12-01, after the reference game's character shaders - notes in `dev/cd-shaders/characters/`).** New G-buffer materials: 10 an eye, 11 cloth (9 hair, 4 skin as before); what a person's pixel keeps in gbuffer1.b is in `shaders/people_gbuf.glsl` (hair: the strand's direction as an angle in a frame built from the stored 10-bit normal - `people_gbuf1` in people.glsl quantises the normal first so writer and reader build the same frame; eye: its occlusion; else roughness). *Hair*: the strand model the reference uses (R / TT / TRT, its constants: `people_light.glsl people_hair_spec`) about each pixel's strand direction, read off the hair texture's own lines (`people_hair_tangent`: four taps, the direction of least change; MakeHuman hair has no flow map; painted hair runs down the head) + a wrapped multiple-scattering stand-in (`people_hair_multi`, x0.35); hair cards stay dithered (shadows: contact shadow from the depth picture; the cards are not in the body's ray-tracing copy). *Eye* (`people_eye`): the eyeball mesh is the wet cornea (roughness 0.035, F0 0.025; its highlight and the traced reflection of the world are the catch-light); the iris is read where the view ray refracted at the cornea meets a dome 2.2 mm deep (3 fixed-point steps; iris centres of the atlas tile `kEyeC0/1`); the pupil opens with the sun low (radius 0.25 .. 0.46 of the iris); occlusion grows to the corners (x0.45 at 2.4 iris radii) on the sky, the reflection and the highlight. *Cloth* (regions 2-4; not the medic's tape): the reference's sheen (inverted-Gaussian D, cloth visibility, sheen colour from the albedo, `people_cloth_spec`) replaces the sun highlight; a plain weave (2 texels a thread) in the normal, faded out before it is under two pixels a thread (`people_weave`). The sheen and the hair's lobes are used for the lamps and the hand flashlight too; under the sky and the ground's light cloth takes a sheen reflection (the sheen colour x 0.15 + 0.6 (1 - N.V)^3, a fit of mine) instead of the plain one. The iris disc lies across the eye's axis, which is found from the normal (a point r shown iris radii out is tilted by asin(r / 2.05)). The iris's size: on the game's eyeballs the texture's iris filled nearly the whole opening of the lids (also with `VIBE_OLD_EYES=1`: the mesh and texture, not the shading) - about 60 % of the opening's width where a real one is about 40 %; it is drawn at `kIrisShow` = 0.66 of its texture size (`people_iris_remap`: the iris read scaled up inside, the white stretched from the iris' edge to its own edge outside). The catch-light: the sun's glint on the cornea has its lobe spread to alpha 0.06 (same energy; a dot of 2 - 3 px close up, about 3x the sunlit skin round it); lamps are sphere lights already; the sky and the room come by the traced reflection. `VIBE_OLD_EYES=1` (scene.lp_flags bit 4096, light_port.cpp): the eyes as before. Hooks: `VIBE_NPC_CAM=<who>,<m>,<deg>,<h>,<aim>` (the fifth number: the height looked at, e.g. 1.5 for a face), `VIBE_TEST_LOOK_CAM=1` (everybody within 12 m keeps looking at the camera), `VIBE_PEOPLE_HEAD=<n>` (every woman / man has face n: 11 long hair, 12 a braid). Not done: no wrinkles (the reference has expression wrinkle maps for faces only, none on cloth by joint bend); no dual-scattering volume.
- Not done: no dual scattering or hair density volume for the hair (the cards are lit as strands, nothing more); no fuzz; the specular is blurred with the diffuse (the deferred pass writes one colour); headgear is one size (a bigger head may show through a helmet); the five outfits were seen in one picture, the faces in one.
- **Builds and women (2026-11-30).** `make_people.py` section 3b `BUILDS`: five more bodies, each a whole MakeHuman human with MPFB's game-engine rig fitted to it - a slim and a heavy man (`_b1`, `_b2`), a woman, a slender and a curvy woman (`_b3`..`_b5`) - and the outfits fitted to each by MPFB (`people_body_<outfit>_b<k>*`; the men's builds: fatigues, tee, civil, work, jacket; the women's: the soldier's kit, tee, work, and three of their own from MakeHuman's CC0 system assets - a blouse and pencil skirt, a T-shirt and jeans, a T-shirt and shorts). A build's file carries ITS joints in the bone table; `body_push_pose(keep, build)` puts the soldier's pose on them (each bone turned as the clip turns it, each joint carried by its parent's turn along the build's own bone, plus what the pose moves it beyond that - the hips' bob, a ragdoll pulling apart): one skeleton, one animation set, limbs of their own length. The neck is shared so every head fits: a build is scaled from the feet until its neck is at the soldier's height, its neck and head joints are the soldier's, its neck vertices are its family's (the soldier's for men, the first woman's for women - and the women's heads are made on that neck). Women: five faces (8..12, finer - `BEAUTY` face targets - two new with long hair and a braid), their own skin texture (look block row 0 a = 2, `people.glsl`), about half of the office and station people and fewer under arms (`people_look`); in offices mostly blouse and skirt. The atlas is 4096 x 5120 now (a fifth row for the women). `npc::Dress` chooses, `MpAvatar::build` remembers the build a pose was put on (`people_body_build`: 0 when the files are missing). Two-piece garments are coloured top / bottom per connected piece (`by_island`). Test hook: `VIBE_NPC_CAM=w-<who>` (a woman who fits). 180 files, 61.5 MB; about 73 MB of meshes on the GPU. A sixth, an average man (`_b6`, muscle 0.5), is most men's body since the soldier's own (muscle 0.78) read as a bodybuilder: a third of those under arms and a few civilians keep it (195 files, 81 MB on the GPU).
- **A bullet's impact (2026-11-30).** `CharacterAnimator::impact_layer` (input `impact_seq / impact_point / impact_dir / impact_power / impact_limp`, model space): the bone whose span passes nearest the hit and up to five above it each take a turn r x J over (r^2 + 0.02) (r from its joint to the hit), 0.45 less each step up; they spring back at 2.2 Hz (a swing past and back), dying at 1.4 Hz damped, at most 35 degrees a joint. Last layer of every mode, so it rides on a death clip (npc_world.cpp sets it when the reaction starts; the ragdoll takes the parts' motion at the hand-over) and on other players' hits (multiplayer.cpp). **Wounds**: `avatar_wound` keeps where the bullet's line passed nearest a bone, in that bone's rest space (up to three, `MpAvatar::wounds`; they go over to the corpse; a body on the ground shot again gets one where the ragdoll part was struck); each frame two rows after the look block (`kWoundRow` = 64 x 3: the palette region is 66 bones now) give where it is and its age; `people.glsl people_wounds` draws it along the bullet's line - a small hole in, a larger one out, blood that spreads over a minute and runs down, wet, drying browner.

**What people carry** (npc.h `Item`, `View::item`, acts `PutDown` / `PickUp`; wire format 6, 28 bytes an agent, protocol 12):
- The NPC engine (`npc.cpp` "WHAT PEOPLE CARRY"): the pad's crew go about with a toolbox or a tablet, the pavilion's people on the way with a clipboard, a tablet, a coffee or a phone, some visitors with a phone; whoever stood at the pavilion's kitchen comes away with a coffee; a traveller leaves the shop with a bag (or a coffee, or a box) and puts it into the boot of the car before getting in (an act behind the car); a local now and then with a coffee. Somebody who sits down with something sets it down first - on the table in front of the seat, on the desk beside the keyboard, on the bench beside (`npc::item_place`, the same rule both sides) - and mostly takes it up again after getting up; somebody at a machine sets the toolbox down beside it, works, takes it up.
- Shown by `npc_world.cpp` "WHAT THEY CARRY": the things are pieces of the box and the cylinder (a cardboard box, a clipboard with paper and clip, a coffee cup with sleeve and lid, a paper bag with handles, a red toolbox, a phone, a tablet). A hold is the item's frame from the chest and a grip per hand; the animator's new last layer (`anim/hold_layer.cpp`, `CharacterAnimationInput::hold_*`) takes the arm there (two bones, the hand turned to the grip, the fingers closed), eased in and out. Two hands under the box; the cup in the right hand, to the mouth for a sip every 9 - 15 s; the bag and the toolbox at the side, the arm straight; the board and the tablet on the left forearm, up to be read part of the time (the head on it); the phone too - and the ways of walking and standing at a phone now have one. Setting down / taking up: the hands to the place by half the act, the body bent down to a low one (`crouch`), the head on the place. Made by rule, not with text-to-motion: a test game was running (the generator needs 11 - 13 GB of the 16), and the hands have to be solved to the real cup and table anyway.
- Hooks: `VIBE_NPC_NO_CARRY=1` (nobody carries anything, drawn). Not checked: two machines; the acts in motion; whether a cup set down lies right on every table and desk of the station and the pavilion; the crouch to the floor (the motion-matched stand's crouch is the player's).
- **At the bar, the skin, lamp highlights (2026-11-27)**. (1) The diner's counter edge is 0.47 m in front of a stool's middle, its top 0.29 m over the seat; the bar clips (`bar_sit` / `bar_talk` / `bar_idle`), played with the hips on the stool's middle, reached it with the arms out straight (`VIBE_LOG_NPC` "at the bar": the clip's wrists 0.09 - 0.20 m past the edge, 0.04 - 0.12 m over the top). Now the stool's seat line names the counter's edge at its top as its aim (`gasstation.nav`, `make_gasstation.py stool(rest=...)`), the hips sit 8 cm toward the front of the stool, and a new animator layer before the hold layer (`anim/hold_layer.cpp rest_layer`, `CharacterAnimationInput::rest_*`) puts each hand that the clip has out in front at about the counter's height on it: wrist 3.5 cm over the top, 6 - 16 cm past the edge, at most 0.8 of the arm's reach from the shoulder (elbow bent down and out), palm down, fingers nearly straight; a hand raised to the mouth or in the lap is left to the clip. (2) Skin tones (`player_body.cpp skin_tone`, `people_soldier_look`): the table's hues were 22 - 28 degrees in sRGB (too much green against blue: orange); real skin is 15 - 20 at every depth of tone. Now fair 0.78 0.52 0.42, mid 0.47 0.245 0.17, dark 0.12 0.062 0.045 (about 18 degrees, the same brightness), the warmth +-4.5 % (it leaned warm), the soldier's 0.80 0.55 0.45 (was the texture's mean, 23 degrees). Indoors the lamps' fixed colour (`deferred_lighting.frag` lamp loop, 1.0 0.62 0.28, a candle's) still warms every skin: a face under the diner's ceiling lamps measured 27 - 30 degrees before and after - not changed (it is every lamp's colour). (3) Lamps are lit as small spheres in the specular (`deferred_lighting.frag` lamp loop: the highlight from the lamp's point nearest the reflected ray, the lobe widened by its size, normalised (a / a')^2; 17 cm, a candle 2.5): as points, a lamp's highlight on a smooth surface was hundreds of times the lamp - a brushed-steel stool foot by the counter went a glowing white blob (seen with the eye following a walker), an eye (roughness 0.06) a star. Not checked: the blob's view again (it was not reproduced in a still view before the change either); the clips at the bar in motion; other counters (only the diner's stools have the aim).
- **Close looks: faces, cloth relief, hair, mouth (2026-12-07).** (1) The neck cap (a disc for the first-person view) is no longer exported into NPC bodies: it showed as a flat disc round the women's necks and as skin patches through the boys' shirt shoulders (only `soldier_fp*` keeps it). (2) Relief is baked, not guessed: `people_atlas_n.png` (2048x2560, the atlas at half size; normal slot `kTexPeople+1` = 54) holds the garments' own normal maps (`put_normal`) and a fine skin relief (`skin_relief`); `people.glsl people_atlas_normal`. The run-time "darker = deeper" bump (`people_bump`) is gone - it made folds painted in the colour into crumpled plastic. The plain jacket's tile comes from its ambient-occlusion picture (mode `ao`), not its camouflage print. (3) Faces have their own texture: `people_face.jpg` (4096x2048: the three head pictures cut from the 2048 source, about 4x the atlas's head texels, plus teeth / tongue / lash tiles; albedo slot `kTexPeople` = 53) and `people_face_n.jpg` (rg pore / wrinkle normal, b roughness: oily T-zone, drier cheeks; normal slot 53), used inside `kFaceRect` of the skin tile (`people_face_uv`). (4) Hair tiles: mode `strands` takes out the picture's painted sheen band, gutters (edge colour, zero alpha) round hair and brow tiles; the texture-derived hair tangent mixes in at 0.40 (was 0.85: the noisy highlights). (5) Region 10 (u in 40..44): eyelashes (MakeHuman's, weighted from their .mhclo), teeth (lower arch to the jaw, upper to the head: split at the widest height gap between islands) and tongue (jaw), on LOD 0 and 1 of every head; `make_people.py` section 4b. (6) Light: skin wrap (0.20, 0.10, 0.07), was (0.32, 0.15, 0.10) - faces in shade went flat orange; the PEOPLE-6 rim on skin x0.4 (ears glowed from behind). Cost: meshes 99.5 -> 102.1 MB, textures ~28 MB in BC7; the people's passes stay under 0.05 ms, deferred lighting unchanged (0.35 ms at the group close-up). Not done: long hair's crown still shows its card layers (dark gaps between shiny upper cards); faces in deep shade are still dark; no face shapes yet.
- **Face shapes (2026-12-07).** The full-detail heads (`people_head_<n>.qchar`, LOD 0, all 13) end in a QFM1 section: the 52 face units of the usual mobile face-tracking set (names in `engine/face_morph_data.h Key`; 51 have data, tongueOut none) as sparse deltas - per vertex (CSR offsets) a list of key, position delta, normal delta in half floats (14 bytes an entry, game axes, model metres); about 58 k entries over 4.5 k of 6.5 k vertices, 0.84 MB a head. **Made** by `make_people.py` section "4c. FACE SHAPES" (`faces` mode writes only the heads: `blender -b soldier.blend --python tools/character/make_people.py -- <mh_assets> <out> faces`, ~90 s; copy LOD 0 and LOD 1 over): the MakeHuman face-unit pack's targets (`face_assets/faceunits01`, sibling of the MakeHuman assets; `VIBE_FACE_PACKS`), times `KEY_GAIN` (smile, frown, brows, cheeks up), plus correctives in `tune_face_keys` - smile: cheek lift, lower-lid push, a nasolabial bulge and crease; frown: corner depressor, chin raise; browDown: inner gather, glabella bulge; browInnerUp: forehead lift; mouthRollLower: the lower lip up under the upper teeth (f/v). Brows and lashes ride on the skin through their .mhclo; the lower teeth and the tongue are RIGID with the jaw (a turn fitted to the face's own jawOpen: about 23 degrees; jawForward/Left/Right a shift) - carried from the lips they came out in front of the lower lip. The teeth's rows are split per piece at the bite from the teeth alone, the gums (one piece for both rows) vertex by vertex (it was the widest gap of the pieces' heights: 504 or 2860 of 3868 vertices on the jaw, head by head). **Run time** (`vk_engine/people/face_morph.cpp`, `shaders/face_morph.comp`, state `state/face_morph.h`): the deltas of all heads in two storage buffers (11.8 MB), the four nearest drawn full-detail people (`mesh_lod` 0) get a slot; each frame one dispatch a slot sums the weighted deltas of this and the last frame into binding 77 (3 vec4 a vertex: position, normal, last frame's position; one region per frame in flight, 3.0 MB); `cube_skin.vert` adds them before skinning when `pc.grass_params.w` > 0 (1 + the slot's first vec4, set by `draw_player_body` for the head draw only) - and skins last frame's shaped position with last frame's palette: the motion vectors carry the shapes. A shaped face skips the shader's old hand-made pushes, and `npc_world.cpp` gives the animator no jaw / brow / lid for it (`face_morph_drives`). **Weights**: the expression's 8 channels map to face units (`emotion_weights`: smile/frown, stretch/pucker+funnel, browDown/browInnerUp, cheekSquint, noseSneer+mouthUpperUp, jawOpen, brows up/down, blink/eyeWide); visemes (`viseme_weights`: sil PP FF TH DD kk CH SS nn RR aa E I O U) and a timed line (`parse_viseme_track`, `track_weights`: the lips reach 70 ms ahead, linger 80 ms, and PP / FF close over the open shapes) are the way in for an audio-to-face solver later (its 52 weights go straight in; the 16 tongue weights have a place, no shapes). Pairs: `right_of(left)` - the eyes' Left and Right are seven apart. **The mouth's inside** (the owner: "the mouth is bright from the inside"): `make_people.py mouth_cavity` bakes how deep in the mouth each vertex is (0..1) into its normal's LENGTH (1 + 4c; every reader normalises the normal) - the skin where the face's own surface lies in front of it within 3 mm across and it does not face the front (the lips' inside; 10 mm in = full; the crease under the lower lip is kept out), the teeth by their depth behind the lips' front (front teeth 0.12, molars 1), the tongue 0.45..1; `cube_skin.vert` passes it on as `vObjectNormal`'s length, `people.glsl people_in_mouth` makes it MATERIAL 17, "the mouth's inside" (`people_gbuf.glsl`): plain - no light under the skin, no rim - roughness fixed at 0.85, its occlusion (1 at the lips, 0.03 deep in) in gbuffer1.b as the eye's; `deferred_lighting.frag` scales the sky's light, its fill, the bounce and the lamps by it, the sky's reflection by its square and the SUN by its cube (the traced copy of a head has its mouth shut and is looked through so near the face: nothing else shadows the inside - it stood in full sun beside a shaded cheek); a darker albedo alone left a grey haze, `rr_guides.comp` knows its roughness, `light_vis_common.glsl lv_lit_material` lists it (a material not listed there is NOT lit: the forward colour passes through - the first try of it showed exactly the old bright mouth); the tissue's albedo x0.55 at full depth. **Ray-traced copy**: it is LOD 2 and not shaped; its face's front (bones Head .. RightBrow, rest normal forward) is pulled in 3 cm instead of 1.2 (`skin_rt.comp`): shaped lips and cheeks moved through it and its shadow came and went in patches. **Cost** (RTX 4080, 1280 x 720, `VIBE_LOG_FACE=1`): `face_morph` 0.012 ms for one face, 0.016 ms for three; GPU memory 11.8 + 3.0 MB; files +0.84 MB a head (13 heads +11 MB). **Hooks**: `VIBE_FACE_TEST=<unit|viseme|pose>[:w][+...]` | `cycle[:frames]` | `seq:<frames>:<a>,<b>,...` (poses: neutral smile frown browsup blink ah oo ee mm fv), `VIBE_FACE_TALK=1|"<viseme>:<s> ..."`, `VIBE_LOG_FACE=1`, `VIBE_NO_FACE_SHAPES=1`, `VIBE_FACE_CAM=<m>[,<deg>[,<up>]]` (with `VIBE_NPC_CAM=<who>`: face-on before that face, level, fly mode - no collision; `bartender` is the beach bar's), `VIBE_TEST_WEAPON=3` (empty hands for close-ups). Tests `[face]` (`tests/test_face_morph.cpp`). Pictures: `morph_sheet.png`, `morph_talk_strip.png`. **Not done / wrong still**: (2026-12-07 "voice": the lower lip's inside now turns with the jaw, front teeth start at depth 0, the gums' cross-row faces dropped, smile 1.45 - "Talking to people", voices) no wrinkle normal maps (the fragment shader would need the weights); the small-object shadow map (`skin_shadow.vert`) and the ray-traced copy are unshaped; LOD 1 heads have no shapes (a face further off, or a fifth one, falls back to the bones and the old pushes); the open mouth's lower teeth still look smeared in a close-up.

## The crowd: running from shots, hiding, gathering round a body (2026-12-01)

Behaviour rules of the NPC simulation for every person of `npc::World` (station staff, locals, travellers,
the pavilion's, the airfield's and the quarry's people, bus riders, hikers) - not the soldiers at their duty
(runners, guards, drill), who keep their own. Host-authoritative; the rules are plain functions in
`npc/crowd.h`, applied in `npc/npc.cpp` "THE CROWD".

- **Threats** (`World::threat`: place, dB at 1 m, kind): every shot fired (`combat.cpp fire_projectile` - the
  player's and, through it, every remote player's), every blast (`fx.cpp spawn_explosion`), a car crash
  (`car_damage.cpp` sets `CarDamageState::crash_seq`, `npc_world.cpp` passes it on), somebody falling dead
  (`World::kill`, and every new ragdoll from `set_bodies`). AA guns are not threats (the airfield's background).
- **Hearing**: spreading + 0.01 dB/m + what is between - `set_hearing` is the sound environment's probe
  (`sound_occlusion`, the listener's own cabin/room taken off): the nearest 48 people per threat are probed,
  the rest count as half hidden. A burst's next rounds from the same place (within 10 m, 0.8 s) only keep the
  fear up (no probes). Seen (line loses < 8 dB): a shooter within 60 m, a body falling within 60 m.
- **Fear -> mood**: Alert (>= 0.15: stops, turns to the sound - `st_scared` then `look_far`; a seated or busy
  person only looks), Hide (>= 0.45: crouched, `st_scared` over the upper body, back to the threat), Flee
  (>= 0.70: runs to a node of its site further from the threat, never past it, preferring nodes out of the
  threat's line (probe); off a site over the land, steering round roads/water; then hides there). Panic
  spreads to who sees somebody run (18 m). Fear holds 4 s, then decays (tau 25 s); Hide -> Alert < 0.30,
  Alert -> calm < 0.06; calm people get their day back (`crowd_resume`: think afresh, bus riders back to the stop).
- **Nobody is afraid for ever** (owner, 2026-12-01). The cause found: weaker threats that kept coming (flak in
  the sky, crashes, a far gun) each reset the 4 s hold, so fear never fell. Now a threat weaker than the fear one
  has neither adds to it nor holds it (`crowd::rearms`); a source (same place within 10 m, again within 3 s) that
  goes on for 20 s frightens only those close to it (>= 0.7); a blast over 40 m above the ground only makes people
  look, and so does one further than 600 m (the game's far bombardment, every ~10 s 1.3 - 1.9 km off, put
  some 80 people into hiding again and again - found with VIBE_LOG_CROWD); WORN OUT - 100 s not calm with no close threat for 30 s: calm, and from then on only a close threat counts;
  running ends at the safe point, after 30 s, or after 3 s held up (then it hides). `crowd::rearms`, `worn_out`;
  test "ten minutes - shots early ...".
- **Cars**: on the road within 150 m (blast 400) the driver puts his foot down (v_want x1.3 for 20 s); on the
  station's ways it stops for 15 s. Commuters walking to/from the tower run the rest of their walk (`Commute::scare`).
- **Gathering**: per body (`set_bodies`, the game's ragdolls every 0.5 s; ids = ragdoll handles) after 30 - 90 s
  and 20 s without a shot within 200 m, one curious person (calm, within 70 m) every 2 - 6 s, up to 1 + 1 per 10 s,
  at most 9: a golden-angle ring 2.2 - 4.8 m out, facing the body - looking, a phone (`st_phone_dial`), pointing,
  a knee down (`wk_plant`), shaken (`st_upset`). Paramedics within 14 m (`set_make_room`: Medic-dressed views):
  the ring is 2.2 m wider and leaves 60 degrees each side of their way clear, nobody kneels. Body gone or 2.5 - 5
  minutes stood: back to their day. A new shot scatters them.
- **Network**: `View::mood` (Mood in 3 bits + manner in 3), NPC wire format 8 (31 bytes a view), protocol 23.
  Each client can play an alarm on the transition to Flee. Three in five people are eligible within 110 m.
- **Hooks**: `VIBE_LOG_CROWD=1` (events + counts every 60 frames), `VIBE_CROWD_CAM=station|stop[,m[,h]]` (eye
  held at the forecourt / busiest bus stop), `VIBE_TEST_FIRE=<frame>` (a shot from there),
  `VIBE_TEST_CROWD_KILL=<frame>` (the nearest person shot dead), `VIBE_NPC_FAST=<n>` to reach the gathering.

## Hit locations and injuries

A projectile tests the nearest surface along its movement during the frame. `VulkanEngine::avatar_shape` reads the last rendered joints in the actor's build, including the final scale. Fifteen capsules cover the head, chest, abdomen and the two sets of upper arms, forearms, hands, thighs, shins and feet. Only nearby candidates need these transforms. `game/body_hit.h` supplies an approximate standing, seated or crawling pose when animation rows are unavailable. The same segment test works for network players and for the eleven physical parts of a fallen body.

The numbers in `game/hit_site.h` are gameplay tuning. NPCs start with a budget of 100 points. A head hit ends it immediately. Chest hits cost 52 points, or 36 for a uniformed NPC. Abdomen hits cost 35 or 26 respectively. A hit to a hand or foot costs 12. Arm hits cost 19, lower legs 20 and thighs 26. At 70 points from limbs alone the person falls and becomes a live rescue case. The ambulance uses the recorded result even after the fall has moved the injured part. The existing recovery clock resets after 18 seconds without another hit. Scripted removals and destroyed vehicles keep their own rules.

`NpcHit` carries a location and impact strength in the unused positive fraction of its value field. Zero still accepts an older unzoned shot. Values at least one and at most minus one remain vehicle and blast events respectively. Network players receive the resulting damage in their existing `Hit` event.

Up to three wound channels follow their bones through animation and ragdoll motion. Both the head capsule and the mark use `bodyhit::head_center`, 74 mm behind the midpoint of the eyes in head space. Project that centre onto the shot line before storing the mark relative to the bone. The head pivot is close to the neck and can put an oblique forehead mark outside the shader's depth range.

`people.glsl` keeps the silhouette intact. It shades a recess and raised lip on the normal map, using the posed point for the channel and the rest position for irregular edges. A translucent wet margin on skin catches the light. The stain spreads more slowly and farther on fabric. Fine detail fades with the pixel footprint. Head hits use a smaller spray in `people/npc_hits.cpp`. For a close view use `VIBE_NPC_CAM=wait VIBE_FACE_CAM=0.47,20,0.12 VIBE_TEST_NPC_INJURY=290,-1,1.6,1 VIBE_NPC_CAM_STAY=1 VIBE_SHOT_FRAMES=280,291,293,296`.

Run `[bodyhit]` for geometry, outcome and event tests. For an in-game sweep use `VIBE_LOG_NPC=1 VIBE_LOG_MEDIC=1 VIBE_NPC_CAM=id0,2,20,1.4 VIBE_TEST_NPC_INJURY=235,-1,.52,1`. The fourth number selects a target by zone, with 1 for the head, 2 for the chest, 4 for the left upper arm and 14 for the left foot. The log shows the first surface reached, which can differ from the target when an arm crosses the torso.

## What a shot takes off

Added 2026-12-22. `game/gore.h` has the rules, `vk_engine/people/gore.cpp` the bodies, `people.glsl` the look; tests `[gore]`.

- **Limbs.** Bullets do not take limbs, however many: they open the flesh to the bone. A shotgun's blast from within 4.5 m
  (`gore::kBlastReach`) does when four pellets land in one limb (`Loss::strike`, `Site::close`, on the wire too), and so do explosions.
  Losing a limb kills. Not inside a car's cabin.
- **How a limb is drawn.** No mesh is cut. The ragdoll loses that joint (`PhysicsWorld::ragdoll_cut`), and the same skinned body is
  drawn once more under a copy of the pose in which all but the limb is drawn together into the joint; the body's own pose has the
  limb drawn together there. The limb keeps its sleeve, skin and wounds, casts a shadow and is in the ray-traced scene. It costs
  one more body draw while it lies there, nothing for anybody whole.
- **The raw ends.** `gore_stumps` writes them into the last wound slots (w = 10 + ten times the radius); `people_stump` makes bone and
  marrow, bundles of muscle, a rim of fat and the soaked cloth or skin below. A burst head's neck is one of these too.
- **Heads.** The shot that kills by the head (`gore::head_of`): a rifle's blows the skull open
  about half the time and hardly ever bursts it, a pistol's opens it one time in eight, a shotgun's from close by opens or bursts it. An open skull is a wound of size `kOpen` and more; `people_skull` lets the eye's ray
  go on through the part that is gone and shows the inside, or what stands behind. Nobody acts a fall with a limb
  or the head gone: the physics has the body at once.
- **Holes.** A torn wound is a channel, not a dark patch: the pixel's view ray is met with the channel's wall, lit less the deeper
  it is. Through a dead body the eye sees what stands behind it (`gore::half_through`, the length of the wound's axis).
- **Bones.** A rifle's hole in the chest bares the ribs round it and shows a broken one inside (`people_rib`, laid out in the rest pose);
  a limb's hole shows the two ends of its bone, a belly's the gut. All in `people_wounds`: nothing is loaded.
- **Blood that runs.** Three threads go down over skin or cloth from each wound (`people_runs`). Their way is kept in the bone's rest space
  (`Wound::run`): down, following the body less and less the longer it has bled, and packed over the age in the wound's row.
- **Blasts** take limbs off whom they throw at over 3.5 m/s, at most three (`gore::blast_takes`), also off bodies that lie there.
- **Behind him** a narrow jet of larger drops goes out with the bullet, fast enough to reach a wall some metres away (`spawn_blood`).
- **Who keeps his feet** is thrown off his place along the shot and steps back onto his way (a whole motion of its own for most hits: `animation.md` "Whole-body hit motions"; else `anim/stagger.h`): a displacement of the
  drawn body with its velocity, stopped short of a wall. After a fall a limb twitches now and then for a few seconds (`gore_tick`).

To look at it: `VIBE_NPC_CAM=walk,2.6,40,1.4,1.1 VIBE_NPC_CAM_STAY=1 VIBE_TEST_NPC_INJURY=600,606,.6,10` (the zone: `game/hit_site.h`), and
`VIBE_GORE_CAM=<m>,<0 body | 1 limb | 2 chest | 3 head>,<deg>,<up>` for the ends close up.

## Crawling and recovery

`game/npc_injury.h` picks the crawl independently of the limp from the person's
identity. A wounded arm still shortens the reach on that side. The stride in
`game/injury_motion.h` drives movement speed, shoulder loading and hand placement.
Travel advances the pose by distance. Stopping settles the hands and knees on the
ground while breathing and head movement continue.

The eight patterns are a diagonal crawl, low elbow pull, trailing leg, short reach,
belly drag, quick scramble, double pull with a pause and lateral hitch. Even when
both forearms pull together, the knees work in sequence. The contact tests in
`tests/anim/test_injury.cpp` sample a complete stride on level ground and slopes.

After a second injury the first vocal effort waits at least 2.45 seconds.
Up to three cues follow the pull or breathing rhythm, with a different delay per
person. A missed window expires. Standing up, crawling to a stop and taking a new
hit cannot start a backlog of sounds. To inspect the sequence use
`VIBE_TEST_NPC_INJURY=270,370,.52,13 VIBE_NPC_CAM=walk,2.58,72,.72,.36 VIBE_LOG_WORLD_SOUND=1`.

## Injury and alarm voices

The [recording list](reaction-voices.tsv) gives the voice, cue, prompt and generation job for each of the 70 edited takes. The game preloads `assets/sounds/reactions/00.wav` through `69.wav` as 32 kHz mono PCM. Files 00–49 contain five reactions per performer. Files 50–69 add a pull and a breath for each of those same ten voices, generated in Higgsfield. A pull carries up to 28 metres and breathing up to 19 metres.

- `people/npc_reaction.h` uses the appearance key of the rendered person or driver to keep the same voice across events. A first limb hit gets a wince. A torso hit or repeated hit gets a cry. A nonfatal car strike draws a grunt and a glancing bump a wince.
- A person with a single wound can groan once three seconds after the hit. A crawling person uses the exertion cues. Someone who starts fleeing can call out in alarm. These cues leave room for an impact. An actor waits for their last recording to end before speaking again.
- `WorldSound::react` places the sound at head height, with propagation delay, obstruction and distance filtering. Nonfatal damage to the local player plays a quieter, centred reaction outside the crowd budget. Respawning is silent.
- To check timing, use `VIBE_LOG_WORLD_SOUND=1 VIBE_NPC_CAM=w-walk,3,155,1.3 VIBE_TEST_NPC_INJURY=235,380,0.52`. The `[reaction]` lines give the person, take, duration and distance. Unit tests use the `[reactions]` tag.

## People: the plate at the neck, flickering skin, lying down (2026-12-06, night)

The owner: "npcs have strange necks. there is also a weird circle between neck and body" - "skin of npcs is sometimes flickering" - "make poses of npcs better quality." Pictures: `build/trshot/people2_*.png`.

- **The circle at the neck was the neck cap.** `make_people.py write_file(neck_cap=True)` closes the collar with a flat skin-coloured disc for the player's own view down - and wrote it into EVERY body, 16.4 x 19.6 cm about the neck joint. The neck there is 18.4 x 11 cm (a woman's 14 x 10) and lies further forward: the disc stood 7 cm out behind the neck and 2 - 4 cm out in front - on a bare neck (beachwear, T-shirts, blouses) a plate round its base, in a collar a pale shelf behind the neck. Measured in the files (the neck's section at the disc's height against the disc), seen in `people2_neck_before_*`. Now: only the soldier's own body (`soldier_fp*`, the player's) has the disc, and it lies INSIDE the neck (17 x 10 cm about z -0.043); no `people_body_*` file has one - the head's mesh closes the neck (their open edges are the same ring). The 162 files were changed in place, not built again: `tools/character/strip_neck_cap.pl` (takes the disc out: the last 21 vertices and 20 triangles, checked before it cuts) and `fit_neck_cap.pl` (the soldier's); `make_people.py` writes them so from now on. **Rule: nothing is added to a body that is not inside it at every build - a cap, a plug, a filler is measured against the section it closes.**
- **Flickering skin, cause 1: everybody's ray-traced copy was the soldier.** `body_rt.cpp` skins one mesh for the nearest ten people - the soldier in his kit, level of detail 2 - with each person's own bones. A slender woman, the slim or the average man, anybody bare-armed or bare-legged stood INSIDE a copy broader than the skin that is drawn; the lighting's rule for people (`dl_vis.glsl` PEOPLE-7: start the sun's ray 3.5 - 6.5 cm off the skin) only clears a copy within 3 cm. The sun's rays from her skin met the copy: shade in ragged blotches that changed with every frame of the walk (`people2_flicker_before.png`: two frames one after the other; with `VIBE_NO_BODY_RT=1` they are gone - that is the proof). Now the copies come in KINDS (`state/body_rt_kinds.h`; read in `player_body.cpp init_people`, used in `record_body_rt`): kind 0 the soldier in his kit (players, build 0 in the kit); kind 1 + build that build at its barest - the soldier's body in a T-shirt, the men's builds in swim shorts, the women's in a bikini - with a head (the women's own). Every outfit of a build lies on that body or outside it, so no drawn surface is inside its copy. One buffer of rest positions, one of bones and weights, one index list (26 161 vertices, 35 931 triangles in all; 2.5 MB); a slot holds the largest kind; `skin_rt.comp` takes the kind's first vertex. Same number of bodies, the same build of the acceleration structures: no cost. `VIBE_BODY_RT_ONE=1`: the soldier for everybody, as before (to compare).
- **Flickering skin, cause 2: the quarter rate on a limb.** Since 2026-12-05 the sun's shadow and the occlusion are traced for one pixel of each 2 x 2 a frame (`light_vis_join.comp`); the others carry last frame's value if depth and normal agree, else take the join of this frame's samples. On somebody who walks the carried value fails that test on every limb (a few pixels wide, turning), so the edge of any shadow on skin or cloth - a parasol's, the body's own - was drawn from one sample in four: blocks of 2 x 2 render pixels that took another place with each of the lattice's four phases (`people2_flicker_mid_copies_only.png`; with `VIBE_LV_QUARTER=0` the edge is fine - the proof). Now a person's pixels (G-buffer materials 4 skin, 9 hair, 10 eye, 11 cloth) get NO record from the join: the lighting pass traces each of them itself, every frame, as it did before the quarter rate. **Rule: what is thin and moves by itself is not carried.** Cost, measured: see below.
- **Lying on a sunbed.** Three faults, each measured in the pose: (1) the hips were 0.27 m in front of the backrest's hinge, so the back - leaning as the backrest does - hung 13 cm above it: now the hips are in the fold (`npc_world.cpp`, the sunbed branch: 0.09 m from the hinge); (2) the heels had a fixed place 0.88 m out, and a leg of 0.89 m to it means both knees in the air: `CharacterAnimationInput::seat_lie_l / seat_lie_r` - the ankle is slid along the hip's line to its place until the leg is stretched to that share of ITS length (0.965; one in three has a knee a little drawn up, 0.88), so every build lies with its own legs out (test `[lying]`); (3) the head was held level (`seated`: the neck turned back by 0.8 of the backrest's lean) - a sit-up: lying, it rests back with the trunk (0.25). The hands (on the belly, or beside the hips) follow the hips.
- `VIBE_NPC_CAM=sunbed` / `towel`: the eye goes to somebody lying on one.
- **Lying: the hands rest (2026-12-10, agent "sunbed"; the owner: "people on beach chairs are lying, but some have their hands half in the air")**. Measured offline with the new `vibe_animbench <asset> lying` (every build on a sunbed and a towel, hands on the belly and beside the hips, the drawn pose step by step: animator, on the build and the seat, fit, limb guard, joint ranges; `LYING_ONLY=<build>` every step, `LYING_OLD=1` as before) - none of the suspected post steps (table top, easing, joint ranges, shoulder rule, hold layer, sway) was at fault; three things in the pose itself were:
  - *The hand had no lie.* The seat pose turned a hand's fingers "forward and a little down" in the MODEL's space - right for a hand on a knee on an upright seat. A lying body's model is tipped back 36 (sunbed) or 64 (towel) degrees, so every lying hand pointed **21 degrees up on a sunbed and 49 degrees up on a towel**, on every build: the hand stood up off the wrist into the air. Now `CharacterAnimationInput::seat_fingers_* / seat_palm_*` (model space, zero = as before) give a lying hand its lie: beside the hips flat on the mattress, fingers toward the feet (0 degrees); on the belly across it, palm on it; the fingers a little bent.
  - *The wrists' places were one body's.* "11 cm over the hips' line" (belly) is 1 cm inside the soldier's belly and 2 - 9 cm inside the other builds' (a MetaHuman's trunk lies 9 cm lower on the same seat); the limb guard then took the arm out the nearest way - sideways: a MetaHuman woman's elbow 11 cm out, over the bed's edge, the hand beside the belly. "7 cm over the mattress" (beside the hips) was 4 - 6 cm of air under the hand on every build that is not a MetaHuman, and nothing brought a hand DOWN: the guard only takes limbs out of things.
  - *Now*: `engine/lying_pose.h` (the pose's numbers, out of `npc_world.cpp`: the game, the table and the tests pose the same body on the same bed) gives places a little ABOVE any body - 20 cm out of the trunk's line along its own normal (12 and 20 cm up it from the hips: the lower belly, not a woman's chest), 10 cm over the mattress - and names the arms in the limb guard's new `World::settle`: after the pushes, such an arm's hand comes down the way things fall (`World::down`, the pose's space) until its wrist, palm or knuckles lie on something that is UNDER it - a surface facing up: this body's own belly or thigh, the bed; a hip it passes beside does not hold it up. Within `kSettleNear` (14 cm) the whole way, fading to nothing at `kSettleMost` (24 cm): a hand lifted on purpose (a scratch of the head) stays up, and the result is a smooth function of the pose (it is eased in time with the rest of the guard's correction). Cost: 4 points sphere-traced against the guard's shapes, only for the arms named (the lying people within the guard's 30 m).
  - *Measured* (the table's "air under the hand": how far the hand - wrist, palm, knuckles as the limb guard has them - could still come straight down before it lies on the bed or this body; nine builds, sunbed and towel, cm; before -> now): beside the hips 4.0 - 7.6 on the seven builds that are not MetaHumans (0 on the two MetaHumans of the table) -> 0 - 2.5; on the belly the left hand 18 - 23 on the women's builds and the MetaHuman woman (pushed out beside the belly: nothing under it but the mattress), 0 - 5 on the others -> 0 - 0.6 on all. Fingers up from level: 21 (sunbed) and 45 - 49 (towel) degrees on every build -> 0 beside the hips, 4 - 23 on the belly (the belly's own slope). Seen in the game on three MetaHuman identities on sunbeds with the hands on the belly (before: an open hand held out over the belly; now: both on it); beside the hips only by its numbers (`VIBE_LOG_LYING`: the wrists 4 cm over the mattress, which is a forearm's radius), a towel not at all (nobody lay on one in the two runs). The limb guard with the fall in it: 21 - 46 us a person, 25 - 27 without (`VIBE_LOG_LIMBS`, 3 - 4 people in view, 600-frame means - noisy).
  - *Hooks*: `VIBE_LOG_LYING=1` (who lies near the eye, every 300 frames: elbows, wrists, hips and chest after each step, in the bed's frame), `VIBE_LYING_REST_FROM=<frame>` (the old places until that frame: before / after pictures in one run). Tests `[lying]`: the hand's lie on the real skeleton (`tests/anim/test_animator.cpp`), the fall onto a top / nothing under it / too far above (`tests/anim/test_limb_guard.cpp`).
  - *Not done*: beyond the guard's 30 m (and for bodies posed at the lowest level of detail) the hands are the places a little above the body; the elbows are not settled (beside the hips they lie within a few cm of the backrest); a sitting-up-on-a-lounger pose does not exist (a sunbed seat is always lying).
- **Measured** (1280 x 720, render scale 0.5, Ray Reconstruction, the mean of the last eight `gpu-passes` lines, one game copy): somebody walking who fills a sixth of the picture from 2.2 m, before -> the kinds -> the kinds and people traced every frame: `light_vis` 0.79 -> 0.77 -> 0.77 ms, `deferred_lighting` 1.11 -> 1.10 -> 1.32 ms, the passes' sum 8.00 -> 8.05 -> 8.37 ms. That close-up is the dear case (the cost is the people's pixels: three in four of them now trace in the lighting pass); the beach at 13 h with some thirty people between 5 and 40 m in view, one run each, before -> now: `light_vis` 1.78 -> 1.99, `deferred_lighting` 1.41 -> 1.54, the sum 14.64 -> 15.23 ms (run-to-run noise was not measured; the lighting pass's 0.13 ms is the change's own). **All of this was measured and seen WITHOUT an upscaler** (the work tree's build had none): both causes are in what the lighting pass is given, before any upscaler; under DLSS one pair of frames of a clothed walker was looked at afterwards (`people2_flicker_dlss_old_copy_vs_new.png`: no blotches with either copy - not a proof); FSR not at all.
- **Tests**: `tests/anim/test_animator.cpp` `[lying]`. Hooks: `VIBE_BODY_RT_ONE`.
- **Not done / open**: (1) the bar's and the counter's clips sit hunched - the chest rounded over the counter, the head lifted to look ahead - which from behind reads as a short neck; measured, the neck itself bends at most 0.34 rad forward of the chest in `bar_talk` (0.13 in `table_talk`, none in `bar_idle` / `bar_sit`), so it is the back's lean in the clips and not the neck: new clips, not a correction layer (one was tried and took out: it changed 0.05 rad). (2) The edge light on people in shade (`deferred_lighting.frag` PEOPLE-6) draws a strong orange line along bare limbs under a parasol. (3) Desk, table and standing poses were looked at (`people2_pose_*`) and left as they are. (4) Towels: nobody lay on one in the runs looked at - the same code path as the sunbed, not seen. (5) The lamps' choice at the quarter rate (`lv_sel_take`) still serves people's pixels; not looked at by night.

## MetaHuman people, stage 1: a man and a woman beside the old people (2026-12-08, agent "mh1")
The owner (2026-12-07): every person is to become a MetaHuman, and the animations must be right on them. Stage 1 puts one man
and one woman in the game, next to the MakeHuman people, to compare: as the player's own body and as some of the NPCs.
- **Licence rules** (the MetaHuman licence; the repo is public): raw exports (`C:/Users/gillis/dev/mh_raw/<name>`, made by
  the UE project's scripts outside the repo) and everything cooked from them never enter git. The cook lives in the repo,
  its output in **`assets/people_mh/`** (in the repo since 2026-12-08, the four atlases via Git LFS); `tools/release/stage.sh` ships that folder when the tree has it,
  with `METAHUMAN_NOTICE.txt`. MetaHumans and pictures of them are never used to train or test an AI (motion-generator
  comparisons run on the old bodies). Without the folder (a public clone, a fresh worktree) nobody is a MetaHuman and the
  menu does not offer it.
- **The cook** `tools/character/make_mh_people.py` (Blender): `blender -b --python tools/character/make_mh_people.py --
  C:/Users/gillis/dev/mh_raw/mh0_man man` (and `mh1_woman woman`), ~10 s each. Reads the assembled build's FBX (body,
  face, outfit, hair and brow cards) and the DCC export's maps; writes per identity `mh_<who>_body_lod{0,1,2}.qchar`
  (the skin with the outfit, one draw), `_head_lod*` (head, teeth, eyes, lashes, brows), `_hair_lod*` (cards; the far
  level the helmet mesh), `mh_<who>.rig`, `mh_<who>_c.png` / `_n.png` (a 4096 atlas each: colour + card coverage in a;
  normal xy - flipped to +y up, the maps are DirectX's - roughness, specular) and `mh_<who>_cook.log`.
  - **Levels**: the pairs whose neck rings meet exactly (stage-0 facts): game level 0 = face FBX LOD1 (head DNA LOD3) +
    body LOD1 + outfit LOD1 + hair cards LOD2 + brows LOD2; level 1 = head LOD5 + body LOD2 + cards LOD4; level 2 = head
    LOD7 + body LOD3 + the hair's helmet. The body FBX is closed at the neck (no cap needed) and has the skin under the
    outfit cut away already.
  - **Skeleton**: the bone table is the soldier's 62 joints in his order at the person's own places, 4 padding rows
    (62..65: the look block and the wounds of the palette), then 27 MetaHuman joints the canonical skeleton has no joint
    for: spine_01, spine_05, neck_02, the twist joints of upper arm, forearm, thigh and calf, the four metacarpals.
    Canonical -> MetaHuman: Hips pelvis, Spine/Spine1/Spine2 spine_02/03/04, Neck neck_01, Head head, Shoulder clavicle,
    Arm upperarm, ForeArm lowerarm, Hand hand, fingers *_01..03, UpLeg thigh, Leg calf, Foot foot, ToeBase ball; Jaw,
    eyes and lids the face's joints (the lower lip, lower teeth and tongue folded onto the jaw, 40 % of the lip corners).
    Every other joint (the body's ~230 correctives, the face's ~800) is folded into the nearest joint kept; top 4
    weights, renormalised (the log says how much is dropped: 2 - 3.4 % on the 20 % of vertices that had more).
  - **Rest frames**: MetaHuman bones are not at identity rest and the bind pose differs (straight A-pose arms against the
    soldier's forearms forward): per joint a turn Q (a chain of smallest arcs, the hand also rolled so the knuckles lie as
    the soldier's) takes the person's bone onto the soldier's rest direction; the mesh is written in that aligned rest
    (each vertex by its weighted turns: under 20 degrees, so the second blend in the game costs nothing seen) and the bone
    table holds the aligned joints. The person is scaled so the eyes are at the soldier's model eye height; the true eye
    height goes to the rig (`eye_m`), NPCs are drawn that tall (`people_look`: height = eye_m / 1.73).
- **The engine**: a MetaHuman is a BUILD (`state/people.h`: `kBuildMh` 7 the man, 8 the woman; `kPeopleBuilds` 9), so
  every clip, the motion matching, the limb guard, the capsules, the ragdoll, wounds and talk work on it as on the
  MakeHuman builds - no clip cooked again, nothing changed in `src/anim`. The joint map is `engine/mh_people.h/.cpp`
  (no Vulkan; `tests/test_mh_people.cpp` "[mhpeople]"): `body_push_pose` writes the 62 rows as for any build and then the
  extras' rows from the canonical pose: `slerp` between two joints (spine_01 between hips and Spine, spine_05 a fifth of the
  way to the neck, neck_02 half way), `twist_up` (upper arm / thigh: their twist about their own axis undone toward the
  root), `twist_lo` (forearm / calf: the hand's / foot's twist about the bone taken up along it), `rigid` (metacarpals with
  the hand). The palette's character stride `kSkinBones` 66 -> 96 (rows 66..92 the extras). Files `mh_*` are read from
  `assets/people_mh` (`load_skin_mesh`: the first 62 bones must be the canonical ones). Textures: slots 55 / 56
  (`kTexMetaHuman`; `kTextureCount` 55 -> 57, in `cube.frag`, `deferred_lighting.frag` LP_TEX_COUNT, `lsd_capture.frag`,
  `nm_height.glsl`, `part_imp_bake.frag`). Shading: `shaders/people.glsl` `people_mh_surface` - region 16 + 8 x identity +
  part (head skin, body skin, T-shirt in the look's top colour over its occlusion, shorts in the bottom colour, hair cards
  in the look's hair colour, brows, eyes, teeth / lashes / helmet); skin is the MetaHuman's own picture, material 4 with
  its normal and roughness maps; cards' coverage dithered as the old cards; the hair cards get the head-shell normal in
  `cube_skin.vert` as the old ones. The hand-made face pushes of the old heads are off for them; the jaw, lids and eyes
  are joints (blinks, jaw work); no face shapes yet (stage 4).
- **Who is one** (settings, menu "Controls"; only when the files are there): `people_mh` 0 nobody, **1 some** (the default:
  a third of the beach's guests, the lifeguards and one civilian in eight elsewhere - not the bartender, whom the player talks to: her lip sync is made for the MakeHuman heads' face shapes; by a
  hash of their own, the same on every machine that has the files), 2 all but uniforms (soldiers, medics, workers keep
  theirs). They wear the MetaHuman T-shirt and shorts in the colours their look draws, no headgear, their own hair.
  `player_mh` 0 the soldier, 1 the man, 2 the woman: the player's body in first person (arms, legs - no head) and third
  person; **protocol 48**: `PlayerState::body` (PackedState 39 bytes) - the others draw that body (the soldier on a
  machine without the files). Hooks `VIBE_MH=<0|1|2>`, `VIBE_PLAYER_MH=<0|1|2>`.
- **Ray-traced copies, limb guard**: each identity a kind of its own (body + outfit level 2 + head level 2); the limb
  guard measures its shapes on body level 1 + head level 1 (the extra joints count as the joint they ride on).
- **Cost** (measured 2026-12-08, RTX 4080, 1280x720): meshes 8.5 MB on the GPU for both (the people's 102 -> 110 MB),
  textures 4 x 4096 BC7 ~85 MB (the first start after a cook uploads them uncompressed, 4 x 85 MB, and makes the BC7
  copies for the next - engine/tex_cache.h). Level 0: body + outfit 19.5k, head + brows 8.3k, hair cards 11 - 15.5k
  triangles (about twice an old person's head-and-hair). Two people in view at the beach bar: gpu-passes sum 7.00 ms with
  them as MetaHumans, 7.00 without (below the noise); a crowd was not measured. CPU: the extras' rows are 27 slerps / swing-
  twist splits per person posed (well under a microsecond each).
- **Open (stage 2/3)**: hair reads lighter and greyer than its colour in daylight (MetaHuman card atlases draw single
  strands; the coverage is x4 in `people_mh_surface` - the layers of level-0 cards, or real strand shading, next); the
  first-person hands are the MetaHuman's on the soldier's grip (not refitted); no face shapes, no wrinkle maps (the jaw,
  eyes and lids move; the bartender stays a MakeHuman person in mode 1 for her lip sync); one outfit (T-shirt and shorts);
  foot IK, seats, holds and the limb guard's shapes not measured clip by clip on the new bodies; bodies' correctives folded.
  **Stage 3** (its own section further down) replaced the per-identity atlases, the one outfit and the hair's look.

## MetaHuman people, stage 2: every clip on the MetaHuman bodies (2026-12-08, agent "mh2")
The owner: "all npcs recreated as MetaHumans, and animations should be proper on those". No clip is cooked again; what a
body changes is measured per BUILD and fixed in the joint map or for every build at once - never per clip.
- **Measured** (`vibe_animbench assets/character/soldier.qanim builds [out.md] [filter]`, `builds_fit` the same with the fit
  below, `twist` where the clips keep the limbs' roll; `tools/anim/bench_main.cpp` `load_builds` - builds 0..8, the
  MetaHumans from `assets/people_mh` when the files are there, their own joints counted as the joint they ride on, as
  the game's limb guard does). Per build: feet (the ankle over / under where the clip has it, against the build's own
  rest height), seat (the lowest point of pelvis and thighs against the soldier's when seated), lying (the back's), the
  wrists of contact clips (bar, carry, hold, box, drive), the limb guard's depth and in what, the measured flesh, the
  skin inside the light's capsules (`people_caps.h`). `audit` now tests the limbs on the MetaHuman bodies too.
  The per-clip numbers of `audit` (skate, joint ranges, pops, seams, shrug) are the clip's and the same on every body.
- **What the MetaHumans differ in** (the man scaled to the soldier's eye height): legs 4 cm shorter (thigh 0.465 + shin
  0.445 against 0.486 + 0.467), the ankle joint 2 cm higher, the shoulder joint 4 cm nearer the middle (x 0.164 against
  0.204) with a 3 cm longer upper arm, the neck joint 6 cm and the head joint 5 cm lower (the MetaHuman's are at the
  neck's root and the skull's base), the spine joints 6 cm further forward (the body's middle, not its back), a fuller
  belly in the T-shirt (limb guard slab 30 x 23 cm against the average man's 25 x 20).
- **Feet and holds: `engine/build_fit.h`** (no Vulkan; tests "[buildfit]"). A pose made on the soldier's proportions
  and put on a build's joints ends its limbs elsewhere. After `body_push_pose` has carried the pose onto the build (and
  before the limb guard) each leg is bent so its ankle is as high over the build's own rest height as the clip's is over
  the soldier's (at most 8 cm), and each arm whose hand the animator holds to a point (`CharacterAnimator::hand_pin`:
  a weapon's grip, a carried thing, a counter) is bent so the wrist is where the clip's is - two bones, the knee /
  elbow kept on its side, the end keeps its turn, what hangs from it goes along. For a pose of the animator only
  (`pose_finish`, and the picture strips): not for a ragdoll. Every build gets it (the MakeHuman women's feet and
  hands were off as well). Measured over 277 clips (builds / builds_fit): ankle off, mean |e| / p95 / worst cm - MH man
  0.3 / 0.9 / 6.2 -> 0.0 / 0.0 / 0.4, MH woman 0.2 / 0.6 / 4.0 -> 0.0 / 0.0 / 0.3, the MakeHuman women 0.3 - 0.4 /
  0.7 - 1.0 / 4.3 - 4.7 -> 0.0 / 0.0 - 0.1 / 0.4 - 0.7; contact wrists off (bar, carry, box, drive clips, held), mean / p95 cm: MH
  man 6.4 / 8.7 -> 0.6 / 4.3, MH woman 6.1 / 7.7 -> 0.4 / 3.0 (the most in drive: as far as the arm reaches), MakeHuman women 3.8 - 4.0 / 5.1 -
  5.2 -> 0.0 - 0.1 / 0.1 - 1.2, men 0.1 - 1.1 -> 0.0. First person with `player_mh` 1 / 2: the MetaHuman's hands now close on the
  rifle's grips (before, the MetaHuman's own arm proportions left them beside the grips).
- **Twist shares** (`mh_people.cpp extra_rows`, "THE TWIST SHARES"). The clips roll the upper arm against the
  collarbone by 63 degrees at the 95th percentile, the forearm against the upper arm by 28 (`twist`): the forearm's
  roll is kept in the forearm, not the hand. Before, the upper arm's own row carried all of its roll - the flesh at the
  shoulder turned whole while a third of the way down a third did (the shoulder twisted against the arm), and the
  forearm's roll sat whole at the elbow. Now the roll goes along the limb: upper arm / thigh rows 0.25 of their twist,
  their twist joints 0.25 + 0.75 t, the elbow / knee (the forearm / shin row) none of the forearm's own roll, which is
  shared out along the forearm's twist joints with the hand's (t of it), all of it at the wrist / ankle.
- **Limb guard on the MetaHumans**: it measures them on their own meshes (build 7: chest 28 x 20, belly 30 x 23, upper
  arm r 4.3 cm, thigh 7.2; build 8: belly 28 x 20, thigh 8.4) - the extras count as the joint they ride on, as in
  `people/limb_guard.cpp`; the bench and the game give the same sizes. Before the guard, the MetaHumans' arms go
  deeper into the body than the MakeHuman builds' (mean 4.6 / 5.2 cm a clip against 1.9 - 3.4; mostly an arm in the
  belly: shoulders nearer the middle, fuller belly) - the guard takes them out in the game, as for the heavy build.
- **Seats, lying, capsules, ragdoll** (measured, not changed): seated, the MetaHumans' pelvis comes 2 cm lower than the
  soldier's (the MakeHuman builds 0 - 2 cm; table_talk 7.6 cm the most) - the limb guard lifts a
  body out of a seat it is in (World kCarry); lying, the back 3 - 4.6 cm higher (MakeHuman 1.5 - 4.8); the light's
  capsules: 21 / 18 % of the skin inside them (MakeHuman 23 - 47 %: girth 0.97 / 0.92 stays). The ragdoll's parts are
  the soldier's (fitted on him in his kit) for every build, the MetaHumans too - their bodies lie a few cm over the
  ground as every civilian's does. The local player's own body as a corpse is now his MetaHuman (`corpse_spawn`
  without an avatar: `player_build_`, was the soldier).
- **Pictures**: `build/trshot/mh2_clips_<family>.png` (loco, actions, death_carry, bar, dance, seats_car): the soldier,
  the MetaHuman man and woman with each clip at four moments, as the game shows them (feet fitted, limb guard on);
  `VIBE_BODY_CLIP` strips now run the fit and the limb guard (`VIBE_NO_LIMB_GUARD=1` to see the clip bare).
- **Open**: crossed arms (`look_crossed`) on every build: the limb guard lifts the forearms out of each other and the
  belly well forward (all builds 7 - 9 cm deep before it); the ragdoll's parts per build; seated hands on a wheel or a
  table are free unless the caller holds them (hold_hands); face, head and talk are stage 4.

## MetaHuman people, stage 2b: crossed arms, each body's ragdoll, seats and the wheel (2026-12-08, agent "mh2b")
The open points of stage 2. Fixed where they come from: the take, the guard's rule, each body's measured flesh - never per clip.
- **Crossed arms** (`look_crossed`): the generated take had the two forearms 6.3 cm inside each other (an X in one plane before
  the chest) and the limb guard lifted them far forward on every body. Two causes, two fixes:
  - **the take** - `anim/offline/raw_clip.h separate_arms` (the cook, every `--actions` / `--cmu-actions` take: `TakeSource::separate_arms`,
    `cook_main.cpp action_source`): where the forearms' cores (elbow to 3/4 of the way to the wrist - hands that meet on a tool, a
    phone, a clap are no crossing) come closer than 7 cm, the arm in front at the crossing (one for the whole take, by a vote) is
    moved out along the body's forward by a two-bone fit of its wrist; the arm behind stays on the body. It changed three clips:
    `look_crossed` 6.3 cm, `shot_spin` 5.6, `st_cold` 2.4 (the cook prints "arms .. in each other"). soldier.qanim recooked with the
    full line (docs/animation/actions.md); test `[audit]` "crossed forearms".
  - **the guard's rule** (`anim/limb_guard.cpp measure`): a point of a forearm / shin in something was taken out by the END alone, by
    depth / t (t its place along the bone, from 0.35): a forearm in a full belly near its elbow threw the wrist up to 3x as far as it
    was deep. Now such a point moves the end by its depth and the middle joint by min(1, 2 (1 - t)) of it - the bone carried out
    nearly whole - and a third pass runs where the second still found a limb 0.6 - 2 cm deep (faded in with that depth: no pops;
    most people never run it). The guard's unit test (a forearm 13 cm in the chest) leaves 1.4 cm instead of 1.2 (limit 1.6).
  - **Measured** (`vibe_animbench <asset> builds - look_crossed`; the new column "the limb guard moves the wrists" and "a limb left in
    after it"): how far the guard moves the wrists in `look_crossed`, mean / p95 cm - MH man 14.7 / 24.4 -> 5.2 / 6.8, MH woman
    17.0 / 24.8 -> 5.9 / 7.1, average man 11.8 / 19.2 -> 7.0 / 11.0, soldier 14.7 / 19.5 -> 11.3 / 15.5 (the take alone: MH man 9.9 /
    16.1). Over all 277 clips the new rule moves the wrists a little less (MH man mean 3.4 -> 3.2 cm) and leaves less in (slim
    0.41 / 3.0 -> 0.33 / 2.1 cm, average man 0.35 / 2.5 -> 0.28 / 1.8, the rest within 0.03); its single worst frame per build is 1 - 4 cm
    bigger on some builds (slim 35.8 -> 38.8). Picture: `build/trshot/mh2b_crossed.png` (before | after on the MH man | after, another
    moment | the MH woman).
- **Each body's ragdoll** (`engine/ragdoll_joints.h part_scale`, `people/ragdoll.cpp corpse_spawn`): the parts are fitted once on the
  soldier's mesh in his kit; every build now takes them times its share of his, from the limb guard's measurements of each build's
  flesh (`vk_engine/state/limb_guard.h`, the guard's state now in its own header): radius by radius, the torso by the deeper / wider of
  belly and chest, the hand / foot / skull box by its part's radius, held within 0.6 .. 1.4. The MetaHuman man: pelvis 1.04, torso depth
  0.82 width 0.79, head 0.83, upper arm 0.64, forearm 0.66, thigh 0.80, shin 0.66 (logged once per corpse: "[ragdoll] build N: its parts
  x the soldier's"). Not with the guard off (`VIBE_NO_LIMB_GUARD`): the soldier's sizes. `VIBE_RAG_SOLDIER_SIZE=1`: as before. Test
  `[ragdoll]` "a slimmer build gets thinner parts". **Not measured in the game**: how much lower the bodies now lie (the test scenes
  tried - the body in front at the station, the beach deck - put the corpse into a slope or a deck; the kills at the station lay their
  lowest part on another body); by the sizes a body on its back comes down by about the torso's half depth x (1 - share), 2 - 4 cm, a
  limb by 2 - 3.5 cm.
- **Hands on the wheel** (`character_animator.cpp seated`): a hand the seat pose puts on a wheel's rim is a held hand now
  (`grip_pin_` -> `hand_pin`), so `engine/build_fit.h` bends each build's own arm to it - the MetaHumans' 3 cm longer upper arms left
  the hands off the rim. Seen: `build/trshot/mh2b_driver.png` (`VIBE_NPC_CAM=driver,1.7,25,1.35,0.9`); not measured.
- **Seats looked at** (`VIBE_MH=2`): the diner's counter stool (`mh2b_diner.png`, `VIBE_NPC_CAM=bar,1.9,110,1.25,0.8` from the station):
  on the stool, feet on its ring, hands on the counter; the beach bar's stools (`mh2b_beach.png`). Nothing clearly off - no change.

## MetaHuman people, stage 3: the cast, their clothes, the hair (2026-12-08, agent "mh3")
- **The cast**: up to 64 identities (`engine/mh_people.h kMaxIds`, 48 until agent cast3; builds `kBuildMh` 7 .. 70, `state/people.h`; `people_caps.h kMhGirths` is held to it by a static_assert), listed in
  **`assets/people_mh/cast.txt`** ("mh <identity> <who>": the order is each one's tile of the skin atlas; identities 0 and 1
  are stage 1's man and woman - the player's `player_mh` bodies). Each `mh_<who>.rig` now also says who it is: `sex m|f`,
  `places beach,beachstaff,civil,office,tech` (`mhp::place_bits`), `hair r g b` (linear, from the groom's melanin), `girth`
  (people_caps.h `girth()` reads `g_mh_girth` for the MetaHuman builds). The MetaHumans are made outside the repo (the UE
  project `C:/Users/gillis/dev/mh_project`, `scripts/cast_batch.sh` from `cast.json` - preset, body measurements, hair
  melanin, outfit items; one person per editor session; raw exports in `C:/Users/gillis/dev/mh_raw/<name>`).
- **Who is who** (`player_body.cpp people_look`, the MetaHuman block): the dress gives the place (beach - its staff with
  the staff bit -, office, technician / garrison = tech, else civil); `mhp::pick_identity` takes, by a hash of the person
  (the same on every machine), one of the cast made for that place and of the person's sex (no one for the place: a
  civilian, the beach's staff fall back to a beach guest; no one at all: the MakeHuman person as before). **people_mh 1
  (the default) = most**: everybody at the beach and its bar but the bartender, half the civilians, office people and
  technicians elsewhere; 2 all but uniforms; soldiers, medics, quarry workers and the bartender (her lip sync is made for
  the MakeHuman face shapes) never. The look block: row 0's a = the identity (the shader's skin tile), row 1 the identity's
  hair colour (+-10 %), rows 2-4 the colours drawn as before (the tinted garments: top, bottom, a third). No network change:
  the identity follows from the person (protocol stays 48).
- **The cook** (`tools/character/make_mh_people.py`, per identity ~15 s, then `--pack`): every garment the build fitted
  (`Clothing/*.fbx`; the Fab items' own meshes only when it fitted none) in the body files, per material slot one of: top /
  bottom / third (tinted by look rows 3 / 4 / 2 over the garment's own occlusion), own (its base-colour picture), shoes
  (leather), hide (sections the build hides: no textures, `M_Hide`). It reads `<raw>/materials.json` (written by the UE
  side's `export_materials` step: every slot's texture / vector / scalar parameters) and `<raw>/game.json` (sex, places,
  hair, overrides `garments`). Beards, moustaches and goatees with cards go into the hair files, below the mouth on the jaw.
  Hair cards: game level 0 the groom's LOD1 (LOD2 when that is over 20 k triangles), level 1 LOD3 (under 6 k), level 2 the
  helmet mesh.
- **Two atlases instead of two per identity** (slots 55 / 56, `kTexMetaHuman`; `world_textures.cpp`): **the skin**
  (`mh_skin_c.png` / `_n.png`, 8192 wide, 1024 high per four identities: each a 2048 x 1024 tile, head picture left, body
  right, 1024 each; the files' uv is the tile's own, `people.glsl people_mh_surface` places it by the identity) and **the
  wardrobe** (`mh_wardrobe_c.png` 8192 x 8192, `_n.png` 4096: garments 1024, hair 1024, brows / beards 512, eyes 512, teeth
  and lashes 256 - each once for the cast, keyed by its source picture). The places are kept in
  `C:/Users/gillis/dev/mh_raw/_tiles/wardrobe.json` with the tiles (`.npy`), so a cook of one person never moves another's.
  Regions: 16 + part (0 head skin, 1 body skin, 2 / 3 / 12 tinted garments, 10 own colours, 11 shoes, 4 hair cards, 5 brows,
  6 eyes, 7 teeth, 8 lashes, 9 the far helmet); `cube_skin.vert` gives region 20 (hair) the head-shell normal.
- **The hair** (the owner: "grey and noisy"). Two causes. (1) A MetaHuman card atlas (`CardsAtlas_Attribute`: r the
  strands' coverage, g / b a per-strand value spread into the gaps, a unused; no colour - it is the groom's melanin) draws
  single strands a pixel or two wide, 13 % coverage; dithered as they were they fell between pixels and the background
  showed through. The cook now makes **locks**: the coverage spread across the strands and set against the most of it
  near by, so each card is a whole lock however sparsely its strands are drawn, the tips thinning; the strands go into the
  colour (gaps darker, the root third darker, a little per-strand variation, mean 0.5); the strand's direction (the
  structure tensor of the strands, smoothed; root to tip) into the normal atlas' rg - the lighting's tangent. (2) In daylight
  the people's edge light (`deferred_lighting.frag` "PEOPLE-6: THE EDGE") added 40 % WHITE light along every surface seen at
  a grazing angle - a head of hair is nearly all that: brown hair read light grey (`VIBE_PEOPLE_FLAT=1` showed it dark brown).
  For hair (material 9) the edge light is now in the hair's own colour (x 1.6). Before / after:
  `build/trshot/mh3_hair_before_stage1.png`, `mh3_hair_after.png`.
- **Hooks**: `VIBE_MH=<0|1|2>` (people_mh), `VIBE_NPC_CAM=group2|sunbed|bar...` with `VIBE_FACE_CAM` for the pictures.
  Tests `[mhpeople]`: the rig's cast lines, `pick_identity`.
- **Levels of detail** (game level = `body_mesh_lod`: 0 above 300 px tall, 1 above 100, 2 below; hysteresis): per person
  three draws - body with every garment, head, hair. Level 0 ~11-17 k vertices body (the body's LOD1, each garment at most
  6 000 triangles), ~7-8 k head (LOD1 + brows LOD1), hair cards LOD1 (at most 20 k triangles); level 1 ~5-6 k body
  (garments at most 1 500), ~1.4-2.8 k head (brows LOD4), cards LOD3 (at most 6 k triangles); level 2 ~1.7-1.9 k body
  (garments at most 400), 240 head (DNA LOD7), the hair's helmet ~500 - about 2.5 k vertices a person. A garment without
  levels of its own (some Fab items have only LOD0) or over the limit is collapsed (Blender's Decimate) for that level.
  Head and body of a level are the pairs whose neck rings meet exactly. Card vertices are shared across their split
  normals (the shell normal lights them). The ray-traced copy is level 2 (as stage 1).
  **A fourth, "far" level** (one merged ~800-vertex mesh under 35 px) was built and measured from the car park over the
  whole beach (people_mh 2): GPU 8.83 ms with it, 8.78 without, the MakeHuman people 8.86 - no gain, so it is not in.
- **The far rule (2026-12-13, agent "farlegs")** - the owner: "police agents from distance don't wear jeans. Only close up
  you see it appearing". Root cause, in the cook (not the engine: one draw per person, no per-garment cull, nothing
  streamed late): each garment is collapsed (Blender's Decimate) to the level's budget - 400 triangles at game level 2,
  a person under 100 px. The parametric carpenter trousers (item 503) are 385 loose pieces at their coarsest level (leg
  panels, pockets, hundreds of stitches and loops); a collapse cannot go below a loose piece, so the 353 small ones kept
  their triangles and the PANELS were collapsed away - 900 slivers with 5 % of the surface. The skin fit then found no
  cloth over the legs and left the skin in: bare legs at level 2, trousers at levels 0 and 1. Everybody who wears them
  was hit, in every outfit that keeps them: grace (own, police, pilot), orlando (own, police, worker), ilse (own, medic,
  shirt), theo (own, shirt_rolled) - 11 of the cast's 108 body sets; two of the three police officers. **The rule**: a
  garment that is clothing at level 0 is there at every level. The cook measures what a collapse keeps
  (`make_mh_people.py collapse_kept`, `FAR_KEEP` 0.85 of the surface, and no more than 1.5 x the budget); when it does not,
  only the main pieces (the biggest ones, 95 % of the surface) go into that level, welded where they meet, and are
  collapsed as one cloth (the trousers: 440 triangles, 93 %); failing that the level gets twice the triangles, again and
  again. The files as they are: `engine/mh_people.h worn_cover` (a file's surface per part) and `far_missing` (garments
  over `kWornMin` 0.15 m2 at level 0 with less than `kFarKeep` 0.5 of it at another level); tests `[farlegs]` walk every
  outfit of `cast.txt` + `mh_<who>.outfits` x levels 1 and 2 - a cook that loses a garment fails the unit tests. Recook:
  `tools/character/recook_bodies.sh assets/people_mh <who> ...` (levels 0 and 1 came out byte-identical). Left as they
  are (within the rule, measured): the workers' third-colour part at 0.6 of level 0 from level 1 on; the tops of cole,
  dominic, mikel and novak 2 - 3 x larger at level 2 (less of them left out under what is worn over them).
- **Cost** (measured 2026-12-08, RTX 4080, 1280 x 720, day, the UE editor closed; people_mh 2 against 0 - the MakeHuman
  people - at the same views): the beach from above the bar (dozens of people, most at level 1-2) GPU sum 7.21 ms vs
  7.25; the whole beach from the car park 8.72 vs 8.72; at the bar 9 m from the dance floor 7.99 vs 7.88 (+0.1 ms). CPU:
  update 0.46-0.49 ms and draw build ~2.0 ms either way (the identities change no work of the animation; the 27 extra rows
  per person as stage 1). Memory for 22 identities: textures 240 MB (skin 2 x 8192 x 6144 BC7 with mips 134 MB, wardrobe
  8192 colour 85 MB + 4096 normal 21 MB), meshes ~104 MB of the people's 206 MB on the GPU; the ray-traced copies 40 kinds,
  75 k vertices. The wardrobe atlas is 55 of its 64 M texels full: more garments want a second atlas or 512 tiles.
- **Open**: faces stage 4 (ARKit shapes, wrinkle maps); the bartender is still MakeHuman; garments that the person's colour
  tints come from their occlusion only (the garment kits' colour masks - two colours, prints - are not read); some Fab
  garments' small pieces (a zipper, a drawstring) take the top colour; a few garments show dark specks where their pictures
  have holes; facial hair only when the groom has cards (stubble styles have none: baked into the skin by the build);
  `cast.txt` keeps the cast's order - a person's tile moves only when the cast list is rebuilt.

## MetaHuman people, stage 4: faces that talk, blink and emote (2026-12-08, agent "mh4f")
The MetaHuman heads move the way the old heads do, with the SAME run-time formats: the 52 face units + 16 tongue weights,
`face_morph.comp`, QFM1 deltas, `.face` curves, `talk.cpp`. Before, only their jaw, lids and eyes moved (joints).
- **The bake (offline, outside the game)**: `tools/character/mh_face_shapes.py` (numpy; Blender's own python will do) runs
  `tools/character/mh_face_bake` (C++, OpenRigLogic - MIT, not in the repo: `cmake -S tools/character/mh_face_bake -B <dir>
  -DORL_DIR=<OpenRigLogic>`; exe at `VIBE_MH_FACE_BAKE`, default `dev/mh_project/tools/mh_face_bake_build/Release`). Per face unit
  the rig's raw controls come from the UE mapping pose's curves (`mh_raw/_archetype/arkit_mapping.json`: the controls whose
  value at that pose differs from the default pose by more than 0.05, the tongue's only for tongueOut); `mouthClose` = lips
  together over an open jaw minus the open jaw; the 16 tongue weights from the rig's tongue controls (roll = bend / twist,
  stretch = out 0.6 + narrow 0.5). RigLogic (scalar, float, quaternions; local turn = neutral x delta) gives the joints with
  their correctives (PSDs), every mesh of the DNA level is skinned with the DNA's own weights (12 influences). The rig at rest
  gives the DNA back exactly (0.00000 cm).
- **Which levels**: game level 0 = DNA LOD 3, level 1 = DNA LOD 5 (the pairs `make_mh_people.py` cooks); level 2 stays bones only.
- **Matching** the cooked head (`mh_<who>_head_lod<n>.qchar`: deduplicated, reordered, in game axes and size) to the rig's
  vertices: a signed axis swap + scale + offset fitted on the skin (DNA cm, +z front -> game metres scaled to the canonical eye
  height, -z front), then the skin by its uv (the head tile's: u/2 + 64, 1 - v) - near the neck ring the build fitted the
  neck to the body, up to 6 mm off - teeth, eyes and lashes by place (< 0.25 mm). Brows (a groom, not in the DNA) take the mean
  move of the 4 nearest skin vertices. Median match 0.02 mm, all 22 people, both levels, every vertex found.
- **Out**: `assets/people_mh/mh_<who>_head_lod{0,1}.qfm` - the QFM1 section ALONE (`face_morph_data.h`
  `parse_face_shapes_section`; the .qchar's own parser still reads one at its end); deltas under 0.1 mm with a normal turn
  under ~0.6 degrees left out. Normal deltas: the qchar's normal turned the way the rig turns the smooth normal there. (2026-12-09: from the cooked mesh's own triangles, 20 degrees at most a unit - "MetaHuman faces and clothes: normals of the cook".)
- **The mouth's inside** (material 17): the same rule as the old heads - depth into the normal's length (1 + 4c). Skin:
  between the lip corners, 22 mm up/down, behind the corners, not facing the front - 12 mm in = full; teeth / gums / tongue by
  depth behind the lips' front (front teeth 0). The ONE change made to the cooked `.qchar` (its normals); idempotent.
- **The cook**: `make_mh_people.py` calls `mh_face_shapes.cook()` after it wrote a person's heads (`--no-face` skips it);
  standalone `python tools/character/mh_face_shapes.py --all C:/Users/gillis/dev/mh_raw` (all of cast.txt, ~50 s).
- **Run time** (`people/face_morph.cpp`, `state/face_morph.h`): heads `kPeopleHeads + 2 x identity + level`
  (`mh_head_key`) beside the old heads; a MetaHuman (`mh_of_build(a.build)`) is a candidate at level 0 AND 1 (the old heads only
  at 0); the four nearest of either kind get the slots. `face_morph_gp_w(id, drawn mesh)` shapes only the very mesh the slot was
  made for. `kMaxVerts` 8192 -> 12288 (a MetaHuman level 0 with brows: up to 8.8 k). Everything else as before: emotions,
  `talk_face_add`, the tests' hooks; blinks and eye darts stay the lids' and eyes' joints; `face_morph_drives` gives the
  animator no jaw / brow / lid for a shaped face (this also fixes MetaHumans near the eye, which took an OLD head's slot and so
  lost their jaw and brows). The tongue's 16 weights now have shapes (MetaHumans only; the parser maps their names).
  **The shapes' buffers are now in video memory** (copied once through a staging buffer, `gpu_async_submit`): the mapped
  kind was read over the bus - with 42 MB the pass took 0.3 - 0.6 ms.
- **Cost** (RTX 4080, 1280 x 720, `VIBE_LOG_FACE=1`): `face_morph` 0.012 - 0.018 ms for 1 - 4 faces (before the staging
  fix, with the MetaHumans' shapes: 0.3 - 0.6 ms). GPU memory: shapes 41.8 MB (the old heads' 11.8 + the cast's ~30: 22 people x
  levels 0 + 1, 1.9 M entries x 16 B), output 4.5 MB (was 3.0). Files: 26.5 MB of `.qfm` (level 0 0.6 - 1.4 MB, level 1 0.1 -
  0.4 MB a person). Bake: ~2 s a person.
- **Hooks**: `VIBE_FACE_CURVE=<file.face>[,<frame>]` (a recorded line on the nearest shaped face, from that frame: video in step
  with its .ogg). Pictures / video (`build/trshot`): `mh4f_morph_sheet_man.png`, `mh4f_morph_sheet_woman.png` (neutral, jawOpen,
  smile, blink, aa, O, E, PP, FF, browsup), `mh4f_talk.mp4` + `mh4f_talk_strip.png` (a MetaHuman woman speaking
  `voice/nadia/beach` through its .face curve). Recipe: `VIBE_MH=2 VIBE_NPC_CAM=w-group2 VIBE_FACE_CAM=0.55 VIBE_TEST_WEAPON=3
  VIBE_FACE_CURVE=assets/voice/nadia/beach.face,1500 VIBE_SHOT_SEQ=2,200` (player at the beach, 2030 26 2700), 2000 frames.
- **Not done / open**: facial hair cards (7 of 22: beards, moustaches, goatees - in the hair file, rigid on the jaw bone) do not
  follow the shapes: a beard stays when the jaw opens (needs the hair draw shaped too, or the jaw as a bone); no wrinkle maps
  (the 82 animated maps exist only at DNA LOD 0/1, not the levels the game uses); the format has no pair correctives - RigLogic's
  correctives act inside each unit's pose only; jawOpen is linear deltas (the teeth shrink a little at half open, as the old
  heads'); the bartender stays MakeHuman (her lip sync is untouched); the ray-traced copy and the small shadow map stay
  unshaped (as for the old heads); gains are the rig's own (no per-unit tuning as `tune_face_keys` does for the old heads).

## MetaHuman people, stage 3b: dressed properly, their own colours (2026-12-08, agent "mh4c")
- **The outfit rule** (the owner: a woman of the cast showed bare below a long-sleeved swimsuit whose kit item has no briefs):
  `make_mh_people.py` "THE OUTFIT RULE" - every identity must wear a lower-body garment (trousers, jeans, shorts, a skirt,
  briefs, a one-piece with legs: words in the material names, `BOTTOM_WORDS` / `LOWER_WORDS`, or `game.json` "garments"
  naming one "bottom"), every woman an upper-body one; else the cook prints `OUTFIT RULE: ...` and exits with code 3
  before writing meshes or rig. `--check-outfit` runs only the rule. The two swimmers got shorts over the swimsuit (cast
  re-exported in the UE project); Zuri's places beach,civil (no crop top at the office).
- **Garment pictures made of tiles** (UDIM: `<name>.1001.png`, `.1002` ... - the parametric kit's blouse, top, trousers): read
  side by side into one 1024 tile (u / n; `tex_files`, `load_row`, `ward_uv`); before, they were not found at all and the
  garment was a flat tint. A material on another uv tile with a picture of its own (the jacket's zipper on 1002) is
  shifted back by its polygon's tile. Kit "Bent Normal/AO" pictures: the occlusion is their alpha (red was read: the dark
  specks "holes" on the tank tops and blouses).
- **The person's colours with the kits' masks** (`make_mh_people.py` "THE PERSON'S COLOURS"): a tinted garment's tile keeps
  rgb = the cloth's grey shade where the person's colour goes and the garment's OWN colour elsewhere (a print, a trim,
  stitches, metal), alpha = how much of the person's colour; `people.glsl people_mh_surface` mixes them (the only shader
  change: `mix(c.rgb, c.r * 2 * colour, c.a)`; tiles from before have alpha 1 - unchanged). Parts come from the kits' masks
  (the MetaHuman garment kit's "Masks" g / b = parts B / C; the parametric kit's "Masks 1 - 4" = M1..M4), a part with 15 %
  or more of the garment's surface (sampled on the mesh) is tinted, smaller ones keep their colour. Shoes: all three parts
  in their own colours (before: one). A garment picture with colour (the blouse's burgundy print) stays its own.
- **Natural colours per garment**: the rig carries `tint top|bottom|third r g b ...` (the cook's `PALETTES`: tee, knit, work
  trousers, sweat / yoga, denim, shorts, swimwear), `mhp::pick_tint` takes one by a hash of the person AND the identity
  (`player_body.cpp people_look`; the beach staff keep their uniform colours). Why the old cast sheet was all red: every
  tile was the same person (`VIBE_MH_ID`), whose colours came from the person only.
- **Short hair painted on the skin** (`make_mh_people.py` "SHORT HAIR PAINTED ON THE SKIN"): grooms without cards (buzz cut,
  stubble) were nothing in the game; the cook paints fine grain in the hair's colour into the head picture where a mask
  from the head mesh says hair grows (a hairline round the head against the eyes; the beard's area below the cheeks,
  not the lips). Only the skin atlas' head tile changes (no mesh, no face shapes).
- **Hair cap**: the hair file (scalp hair + beard + moustache) at most 20 k / 6 k triangles at levels 0 / 1, the scalp hair 60 %
  of it when there is facial hair; the part with most triangles goes a card level coarser until it fits (Omari 37 k -> under 20 k).
- **Layers** (`make_mh_people.py` "LAYERS"; game.json `"inset"` / `"tuck"`: {material part: metres}): an inner garment the
  build left poking through an outer one is pushed in along its vertex normals - all of it (Dominic's T-shirt under the
  jacket, 8 mm), or only below the trousers' top (Grace's and Jelena's blouse tucked in, 15 mm: the "holes" in the blouse
  and the red spots on the trousers). Garment pictures' empty texels (black round the uv islands) take the islands'
  colour (`fill_empty`: the shorts' fly piece is mapped there - a black patch).
- **Height**: game.json `"eye_m"` draws a person at that eye height (the creator's height constraint is loose: Grace asked
  1.67 m, came out with her eyes at 1.46; now 1.56). The whole person is scaled; the mesh is unchanged.
- **The black rectangle at the chest** in the cast sheet is the phone of the person the sheet is taken on (`look_phone`,
  `npc_world.cpp kPhone`, seen from its back) - not a bug.
- Tests `[mhpeople]`: the tint lines and `pick_tint`.

## MetaHuman people, stage 5: beards that follow the face, stronger units, pair correctives (2026-12-08, agent "mh5f")
Stage 4's open points, with its formats kept (QFM1, the 52 + 16 names, `face_morph.comp`, `.face` curves, `talk.cpp`, material 17).
- **Facial hair on the shapes** (7 of 22 people: beards, moustaches, goatees). Before, the cards sat rigid on the jaw joint, and a
  shaped face has no jaw joint (`face_morph_drives`): the mouth opened behind a beard that stayed. Now
  `tools/character/mh_beard.py` (called by `mh_face_shapes.cook()` per level, a file of its own, not the clothing cook) finds the
  facial-hair run at the END of `mh_<who>_hair_lod<n>.qchar` (make_mh_people.py writes those cards last; by their `fhair_*` tiles in
  `_tiles/wardrobe.json`), splits it into cards (connected triangles), and binds every card vertex to two head vertices of the same
  level's skin (outside the mouth): the one it lies on and the one its card's ROOT lies on (the card's vertex nearest the skin), with
  t = how far it is off the skin (3 mm: its own, 13 mm and more: its root's) -> `mh_<who>_hair_lod<n>.qfb`
  (`engine/face_morph_data.h FaceBind`; refused with a warning when the hair or head file has another vertex count = cooked since).
  Run time: the bindings of the whole cast go to the START of the face shapes' output buffer (`state/face_morph.h kBindUints`, 1 MB,
  uploaded once; the slots' regions follow at `kBindVec4`); `face_morph_gp_w(id, hair mesh)` gives the hair draw of a shaped
  MetaHuman `2^22 + region + 16 x table`, and `cube_skin.vert` adds `mix(delta[own], delta[root], t)` of the head's output of this
  frame (position and last frame's: motion vectors; the cards keep the head-shell normal). No extra pass, no extra dispatch.
  Without a `.qfb` (old cooks, unbound levels, the far level 2) the cards stay on the jaw joint as before.
- **Strength** (`mh_face_shapes.py KEY_GAIN`, one table for everybody). The mapping pose already sets each unit's rig controls to 1.0
  (the rig's own top), so the weak units are scaled as deltas: measured as the mean of each unit's largest 0.5 % of moves against the 13
  old heads (which have make_people.py's own KEY_GAIN): smile 20 vs 26 mm -> x1.3, frown 8.5 vs 10 -> x1.25, brows down 7 vs 10.5 -> x1.35,
  cheek squint 6 vs 11 -> x1.5, lips rolled in 6.5 vs 10 -> x1.3, eye squint x1.15, brows' inner ends up x1.1. jawOpen (34 vs 38 mm),
  pucker, funnel, stretch, upper lip up were already at or over the old heads' and stay.
- **Pair correctives** (weights 68 .. 71 of the 72, unused before): the rig's own pose of two units at once (controls summed, held at
  1) less the two alone, keys `pair_jawOpen_mouthPucker` (17 mm at most), `pair_mouthFunnel_mouthPucker` (13 mm),
  `pair_smileL_stretchL` / `pair_smileR_stretchR` (12 mm) in the `.qfm` (`face_morph_data.h kPairNames`, at most 31 characters - a
  key name is char[32]); `facemorph::pair_weights` sets them to the products of the two units' weights after the clamp (face_morph.cpp).
  Measured and left out: jaw + smile 3 mm, smile + cheek squint 2.5 mm, smile + eye squint 0.2 mm, jaw + press 9 mm (press is
  rare in speech). Old heads have no such keys: their weights move nothing.
- **Wrinkles: not done.** The DNA's three wrinkle normal maps (`Head_Normal_Animated_WM1..3`, 2048) are clearly there per pixel
  (99th percentile 17 - 26 degrees off the neutral normal at 1024), but at the game head's vertex spacing (DNA LOD 3, ~2.6 k skin
  vertices; 17 - 33 texels of 1024) they blur away to 2 - 6 degrees - per-vertex normal deltas would not show. Per pixel needs the
  maps (or one shared set) in the atlases, per-vertex activations passed to the fragment shader (a new varying in `cube.vert`,
  `cube_skin.vert`, `cube.frag`) and a blend in `people.glsl` - the people's lighting files of another session; left for that.
- **The dark faces** (stage 4's pictures): not the cook. The skin tile is the export's `Head_Basecolor` texel for texel (sRGB in,
  `R8G8B8A8_SRGB` atlas; side by side checked), and a MetaHuman and a MakeHuman person at the same spot are lit alike
  (`VIBE_MH=0` / `2`, `VIBE_NO_BODY_RT`, `VIBE_PEOPLE_FLAT` changed nothing that matters). The stage-4 man stood under the service
  station's roof, the woman's own albedo is a darker skin and she was lit from behind. The tone curve makes the older man's
  rosy skin redder than his picture in the export reads. Not changed.
- **Cost** (RTX 4080, 1280 x 720): the `face_morph` pass 0.014 ms with 4 faces (as before: the compute is unchanged; the pairs add
  entries only where they move); the people's draw (`w_viewmodel`) 0.11 - 0.12 ms with and without the beard bindings at the diner
  (4 shaped bearded faces) - below the noise. GPU memory: output 4.5 -> 5.5 MB (the 1 MB table; 0.4 - 0.6 MB of it used by the
  cast), shapes 41.8 -> 43.4 MB (the pairs). Files: `.qfb` 0.6 MB for the cast, `.qfm` 26.5 -> 28 MB.
- **Pictures / video** (`build/trshot`): `mh5f_sheet_man_before.png` / `_after.png`, `mh5f_sheet_woman_before.png` / `_after.png`
  (neutral, jawOpen, smile, frown, blink, aa, O, E, PP, browsup - the diner's bar, `VIBE_MH_ID=13` / `1`), `mh5f_cmp_jaw.png` (the
  goatee with the jaw open, before / after), `mh5f_talk.mp4` + `mh5f_talk_strip.png` (the bearded man, then the woman, speaking
  Nadia's lines through their `.face` curves; the man's audio pitched down for the video only). Recipe: `VIBE_MH=2 VIBE_MH_ID=<id>
  VIBE_NPC_CAM=bar VIBE_FACE_CAM=0.5 VIBE_TEST_WEAPON=3 VIBE_FACE_TEST=seq:40:neutral,jawOpen,... VIBE_SHOT_SEQ=40,9`, player at 2030 26 2700.
- **The cook**: `python tools/character/mh_face_shapes.py --all C:/Users/gillis/dev/mh_raw <out>` after any cook of heads or hair
  (it writes the `.qfm` and the `.qfb` together; a hair file cooked without it leaves its `.qfb` refused, the beard rigid).
- **Open**: wrinkles (above); the ray-traced copy and the small shadow map stay unshaped (as stage 4); a level-1 head's skin is
  coarse (1-2 cm between vertices), so most of its cards follow their root rigidly; stubble that is in the skin picture moves with
  the skin anyway.

## MetaHuman people, stage 3c: the close-up flaws of the cast (2026-12-08, agent "mh6c")
All in the cook (`tools/character/make_mh_people.py`); no engine or shader change, no new draw, the levels' triangle caps as before.
- **Bare skin in bands** (Mateo's chest; every person's arms and legs): the MetaHuman body meshes' uv lies on UDIM 1002 (u 1.01 ..
  1.99) and `skin_uv` clamped it to the tile's right edge - every body texel came from ONE column of the body picture, so the skin
  changed only with height (horizontal bands, no pores, no shading detail). Now the polygon's uv tile is taken off (`skin_uv(..., ut)`,
  as the wardrobe's `ward_uv` did already). The head is on 1001 and unchanged.
- **COVERED LAYERS** (game.json `"under": {"<part of the inner garment's material name>": ["<part of an outer one's>"]}`): the build fits
  a garment worn under another to the BODY, so the two lie in the same place; Dominic's T-shirt came through his jacket everywhere
  (its colour in patches, a speckle where the two fought for the pixel, a dark rim round the jacket's outline, its hem under the
  jacket's) and his jeans' fly through the jacket's front. The inner garment's triangles whose three vertices have the outer garment on
  their normal's line (4 cm inside .. 6 cm outside, a BVH of the outer garment's polygons of that level) are left out; what shows (a
  collar in the V, a hem below) stays. Dominic: tee and jeans under the jacket (5.4 k of the tee's 6 k triangles at level 0 gone);
  Grace and Jelena: the ruffled top under the trousers / jeans (it is tucked in: the "slits" at the trouser pockets were the top
  coming through the trousers where `tuck` had not pushed it far enough). `"inset"` / `"tuck"` stay as they were. The keys are written
  by `mh_project/scripts/cast_batch.sh` from `cast.json` with the others.
- **The grey straps at the shoulders** were not a lining: the MetaHuman body picture has grey underwear painted on it (a sports
  top, briefs). A halter or string-strap top leaves its wide straps free. For women the sports top's texels (unsaturated, in the top
  40 % of the body's uv; and the bottom 15 % of the head picture, which reaches over the shoulders) take the skin round them -
  colour, normal, roughness (`unpaint_top`). The briefs stay.
- **Pocket "slits"**: see covered layers; and the garments' baked occlusion is now at least 0.5 (pocket bags, waistband insides and
  linings were baked near black).
- **Short hair painted on the skin** (buzz cuts, stubble): the hairline and the beard's line on the cheeks thin out irregularly over
  ~1.5 cm (a coarse noise breaks the mask's edge) instead of a painted line; the grain a little stronger.
- **The dark smudge at the hand** in the stage-3b sheet: not a prop. The sheet's person (one agent of a group, `VIBE_MH_ID`) stands
  with a hand on the hip in front of the belly; the smudge is that hand's sun shadow, ray traced against the body's coarse copy
  (`VIBE_NO_BODY_SHADOW=1`, the small shadow map, leaves it; `VIBE_NO_PEOPLE_CAPS=1` too), the stochastic penumbra not settled on
  a moving person. The phone that agent holds part of the time is drawn right (`npc_world.cpp kPhone`). Not changed (the people's
  lighting is another session's); the new sheet is taken with `VIBE_NPC_NO_CARRY=1`.
- **Recook**: `make_mh_people.py` for every identity (`--no-pack --no-face`), `--pack`, then `mh_face_shapes.py --all` (the `.qfm`
  and `.qfb`). Pictures (`build/trshot`): `mh6c_cast_sheet.png` (after; before: `mh4c_cast_sheet_after.png`), `mh6c_dominic.png`,
  `mh6c_grace.png` (straps), `mh6c_grace_pockets.png` (the slits; before the straps fix), `mh6c_mateo.png`, `mh6c_stubble.png`, `mh6c_hand_shadow.png` (the hand-on-hip moment of the phone clip), `mh6c_cast_sheet_upper.png` (face cam, every identity).

## MetaHuman people, stage 3d: hair in several groups, the bartender "nadia" (2026-12-08, agent "mh7")
- **Bare from behind** (the owner: "the blonde girl at the beach has long hair in front, but is bare, no hair, at the rear side").
  A groom's cards can come in several GROUPS (`Hair_<style>_CardsMesh_Group<g>_LOD<n>.fbx`) and the cook read only `Group0`: the
  long straight style (Celeste) has its fringe and front in group 0 and the whole back and the sides in group 1, the updo with
  braids (Jelena) its front edge in group 1. Levels 0 and 1 were bare there; level 2 (the helmet mesh) was whole. Now
  `make_mh_people.py join_groups` joins the groups of a card level into one mesh at import (they share the one card atlas and the
  uv set `UVmap_0`); everything after sees one hair mesh as before. The hair cap (20 k / 6 k triangles at levels 0 / 1) is 15 % wider
  for a groom of several groups, so the groups together stay at the card level one alone had: Celeste 22.1 k / 6.7 k (card LOD 1 /
  3), Jelena 18.0 k / 6.4 k. Facial hair has one group everywhere. Only the two people's `_hair_lod0/1.qchar` changed.
  Checked in game for all 22 identities at levels 0 and 1 (`VIBE_MESH_LOD=1`), back, one side, front: `build/trshot/mh7_hair_back.png`,
  `mh7_celeste_hair.png` (before / after). Test hook `VIBE_FACE_CAM_TURN=<deg>,<frames>[,<from frame>]`: the face cam steps round
  the head (with `VIBE_SHOT_SEQ`: every side in one run).
  Since 2027-01-02 long hair hangs by its weight until it lies on the shoulders or the back (`engine/sway.h kHairHang`): made slanting backward, it used to stay there in the air.
- **The bartender as a MetaHuman: identity 22, "nadia"** (preset Aera, the low ponytail groom, light brown; the parametric tank top,
  the ankle yoga trousers, the casual sneakers - top and bottom are tinted garments, so the bar staff's uniform colours of
  `people_look` (white over near black) dress her; `mh_project/cast.json`). Her place is **`bartender`** (`mhp::kBartender`, a
  place bit of its own, `places bartender` in the rig): `pick_identity` gives her to nobody else and nobody else's face to her.
  **Off by default**: `people_look`'s MetaHuman block keeps the exception for the talker (she stays the MakeHuman woman, her lip
  sync as it was); with **`VIBE_MH_BARTENDER=1`** the talker takes the identity of place `bartender` (none loaded: MakeHuman as
  before; no fallback to a beach guest). No network change (the identity follows from the person and the same switch on both sides
  - a test switch, not a setting).
- **Her clips** (`wk_mix`, `wk_slice`, `till`, stand style 12; `build_fit` as for every build): hands on the counter's top, nothing
  through the bar - `build/trshot/mh7_nadia.png` (old / new, front and side, over the clips' turns), her face shapes
  `mh7_nadia_face.png` (`.qfm` levels 0 and 1; no facial hair, so no `.qfb`).
- **Budgets with a 23rd person**: `kMhIds` 32 (unchanged); the skin atlas stays 8192 x 6144 (24 tiles, 23 used - the 25th person
  adds a row of 1024); the wardrobe atlas 58.0 -> 60.4 of 67.1 M texels (her tank top and trousers are other sizes of garments the
  cast has: two new 1024 tiles; her eyes 512, lashes 256) - six 1024 tiles are left; her `.qfm` files 0.76 MB (face shapes on the GPU 44.2 MB for the 23).
- Tests `[mhpeople]`: the bartender's place.
- **Open**: her lip sync on the MetaHuman face (the other session); the switch becomes the default (and the exception goes) when
  that is in; the `.rig`'s hair colour is the groom's melanin as cooked (0.5 / 0.3).

## MetaHuman faces and clothes: normals of the cook (2026-12-09, agent "facen")
Three dark marks on the bartender, looked for in the cook (`tools/character/mh_face_shapes.py`, `make_mh_people.py`). No engine or
shader change. One thing ties them together: in the bar all light comes from above, so **a normal that faces the ground is nearly
black** - a few such vertices on a coarse mesh are a blot.
- **Face shapes' normal deltas** (`mh_face_shapes.py own_normal_deltas`; the QFM1 format unchanged). Before: each normal turned as the
  rig's coarser DNA mesh turns, and the delta multiplied by the unit's gain. Now: per unit the area-weighted vertex normals of the
  COOKED mesh's own triangles (vertices at one place welded) with the gained positions moved, against the mesh before the move; the
  file's normal is turned by that turn; `KEY_GAIN` on positions only. A unit that sits on another starts from that pose (mouthClose
  on the open jaw, a pair on its two units, gains included). Brows' cards keep their normal. Game normal against the moved mesh's own:
  before the limit below, 95 % of the skin within 0.1 degree for one unit (the old deltas 2 - 3, single vertices 47).
  **That alone did not take the blots away** (measured: the old deltas were only 8 degrees off at the 95th percentile). In a smile
  the cheek beside the mouth's corner bulges over it; a dozen vertices there really turn 35 - 50 degrees toward the ground (ny 0 ->
  -0.6), each a patch of ~1 cm at this mesh's spacing. So `TURN_MOST`: **a unit turns a SKIN normal by 20 degrees at most** (about 8 % of the skin's turns are held back: the mouth's corners, the lips' rolls, the lids; teeth, eyes and lashes turn in full) - the
  smile's lines shade softly, jawOpen and the visemes look as before. With that the bartender's special case (`face_morph.cpp`
  `nscale` 0 for the head of place `bartender`, `VIBE_MH_FACE_NORMALS`) is not needed any more: pictures with the scale at 1.
  `write_cavity` leaves a head file that has its mouth depth already byte for byte.
- **Dark crescents under the bust and black specks at the hem of her tank top.** Not the tile (checked texel for texel in the
  wardrobe atlas), not the baked occlusion. (1) The build tucks a tight top in under the bust: 56 triangles that face the ground.
  `make_mh_people.py` **GARMENT FOLDS** (`soften_folds`): a garment's patch of vertices facing down more than `FOLD_DOWN` (ny <
  -0.45) and under `FOLD_HIGH` (5 cm) tall - so not a sleeve's or a skirt's underside - takes the normals of the cloth round it
  (filled in from the patch's rim; positions unchanged; not the shoes). 130 - 680 vertices a garment over the cast. (2) The specks
  are her trousers' waistband coming through the top that hangs over it: `game.json` `"under": {"yogapants": ["tanktop"]}`
  (COVERED LAYERS, as for the jacket) - 504 of the trousers' 2 528 triangles at level 0 go. **That key must go into the cast list**
  (`mh_project/cast.json`, nadia), from which `cast_batch.sh` writes `game.json`.
- **Dark smears on her neck, jaw and shoulders with the head bowed: not the cook.** They are her own body's sun shadow, and it has
  TWO makers, each of which draws it when the other is off: the ray-traced copy (`body_rt.cpp`, `VIBE_NO_BODY_RT`) and the skinned
  bodies in the small shadow map (`clutter_shadow.cpp draw_skinned_shadows`, `VIBE_NO_BODY_SHADOW`). With BOTH switches the smears
  are gone (pictures, `VIBE_NO_SKIN_BLUR=1`: a stippled shadow of the head and the raised arm on neck and shoulder, which the skin
  blur smears); the same at 12 h and 14 h, under the bar's roof. Two things for the lighting's owner: the copy of every cast
  identity is the level-2 body and head of identity 0 / 1 (`player_body.cpp`, "THE RAY-TRACED COPIES": one kind a BUILD,
  `mh_of_build`) skinned on her joints - measured, that head lies more than the 1.2 cm inset OUTSIDE Nadia's drawn face at 156 of
  1 970 face vertices (up to 5 cm; her own level-2 head: 43); and the shade is drawn where the roof already keeps the sun off.
  Ruled out in the cook: the neck ring (35 / 18 vertices shared with the body at levels 0 / 1, normals equal to 0.0 degrees), the
  head's normals against its own triangles (median 2 degrees), the mouth-depth mark (132 vertices, all inside the lips), the tile.
  The thin dark line under the jaw is the same ground-facing rule (the chin's underside), in every lighting mode.
- **Recook**: `mh_face_shapes.py --all` for the `.qfm` (all 46 change); `make_mh_people.py` per identity for the folds (bodies).
  Pictures (`build/trshot`): `facen_faces_nadia.png` (smile, laugh, jawOpen, frown: before / after with `VIBE_MH_FACE_NORMALS=1`
  / normal deltas off), `facen_faces_woman.png`, `facen_faces_walter.png` (before / after; identities 1 and 13 on the bartender,
  `VIBE_MH_ID`), `facen_tank_top.png`, `facen_bowed_shadows.png` (as drawn / skin blur off / both body shadows off).
- **Open**: the face's special case to be removed by its owner; the cap is one number for every unit; level-1 heads take the same
  rule (not looked at in pictures); the folds rule was looked at on Nadia only (three more people cooked, not drawn).

## Made garments: our own clothes for the MetaHuman cast, from sewing patterns (2026-12-08, agent "cloth1")
The owner: make our OWN clothing, everything free. A garment is a sewing pattern in a text file; a script drafts it to a
body's measurements, sews and drapes it on that body with Blender's cloth simulation, finishes it and saves it for the cook.
Nothing is modelled by hand, nothing bought; the prints are drawn by formula. A trial of four garments on three of the cast.
- **Files** (`tools/character/garments/`): `sew.py` (the whole pipeline, headless Blender), `prints.py` (the tiles: prints,
  weaves, stitching, buttons), `mh_body.py` (a person's WHOLE body out of `body.dna`), `patterns/*.json` (beach_shirt,
  linen_shorts, sundress, waiter_apron), `make_outfits.sh` (the trial: `sew`, then `cook`). `tools/character/mh_face_bake/
  mh_body_dump.cpp` (OpenRigLogic, MIT; built with mh_face_bake's CMake file; `VIBE_MH_BODY_DUMP` = the exe, default
  `C:/Users/gillis/dev/mh_project/tools/mh_body_dump/mh_body_dump.exe`).
  `blender -b --python tools/character/garments/sew.py -- <pattern.json> <raw dir> <out dir> [--over a.blend,b.blend]
  [--preview] [--lint]` writes `<garment>_<name>.blend` (objects `<garment>_LOD1/2/3` = the cook's garment levels for the
  game's 0/1/2, a vertex group a MetaHuman joint, material `made_<garment>`, uv = the panels), `<garment>_c.png / _n.png`
  (the tile, the same for every body), a log, and with `--preview` a picture front / back / side without the game.
- **Why the whole body**: the build's body FBX has the skin under ITS outfit cut away (Jorge in hoodie and cargo trousers:
  10.9 k of 32.3 k vertices left; only Mateo, in shorts, is whole). `mh_body_dump <body.dna> <lod> <out>` writes positions,
  uv, faces and skin weights of a level; `mh_body.py` lays it on the FBX's (checked: under a millimetre on the vertices the
  FBX kept; uv identical). The cloth collides with it, the measurements are taken on it, and the cook draws it.
- **The pattern file**: `vars` (expressions over the body's measurements, cm: chest, waist, belly, hip, belt, thigh, neck,
  shoulder, bicep, heights `z_hps z_sh z_armpit z_waist z_belt z_crotch z_knee`, the neck `nk_half nk_y`, and `front_extra /
  back_extra` - how much longer a taut tape from the shoulder over the chest / the shoulder blades is than the plain height:
  a pattern drawn in heights alone comes out that much too short and its neck opening is pulled shut), `panels` (an outline
  of points; an edge may be a curve `"c"`, a hem `"hem": cm`, carry an `"anchor"`; `"mirror"` makes the other side; `L('panel.
  edge')` is the length of an edge drafted before - a sleeve's cap from the armhole it is sewn to), `seams` (pairs of edges;
  "g" gathered - the longer one is eased in; "r" / "s" force the direction), `fabric`, `print`, `kind` (own / top / bottom /
  third: the cook's tile kinds) and `palette`. `--lint` prints every seam's two lengths.
- **What `sew.py` does**. MEASURE the body (hull girths of slices, rays for the neck and the shoulder line). PANELS: every
  outline triangulated (constrained Delaunay, `res` cm; sewn edges get the same number of vertices). PLACE each panel
  WITHOUT stretching it and clear of the body: `"plane"` front / back, `"wrap"` on a round cylinder about the trunk or an arm
  wide enough to clear it (`"fold"`: a crotch's extensions turn in toward the axis), a panel pinned as a whole (`"pin"`: a
  waistband) round the body's outline - it never moves, the garment hangs from it. ANCHORS: outline points the garment hangs
  from (`"top"` the shoulder's ridge, `"limb"` a sleeve's hem on the arm) are led to their place on the body while the seams
  close and stay there. SEW + DRAPE: the seams are sewing springs, their force keyframed from gentle to firm over
  `sew_frames` without gravity, then `frames` with gravity; the body, the head and (unless `"collide_over": false`) the
  garments under it collide. FINISH: seams welded, nothing closer to the skin than `gap_mm`, set outside the garments under
  it, `"lay"` panels (a collar) laid over the draped cloth from their sewn edge, weights from the nearest point of the body
  (the trunk's only for panels of the trunk; smoothed where the cloth hangs free), hems folded back for thickness at the
  first level, three levels by Decimate, the tile.
- **Lessons** (each cost a failed drape): (1) Blender's "rest shape key" does nothing in a background run (5.3) and
  "dynamic mesh" makes pins useless - so panels must be LAID without stretch (flat or on a cylinder), the laid shape is the
  rest shape. (2) Scene gravity and the sewing force must be KEYFRAMED; a value set between frames never reaches the
  simulation. (3) Sewing at full force flings a panel 20 cm at the body: the cloth crumples for good or passes through.
  (4) The cloth collisions alone do not hold a shirt on the shoulders - anchors do. (5) Two vertices in one place (a
  clamped fold) stop the whole simulation without a word; `sew.py` asserts that the cloth moved. (6) The body is made with
  its arms 35 degrees out: an armhole ring must fit round the arm's root THERE (a ring too small sits on the upper arm and
  drags the neck open; a sleeve narrower than the arm's root crumples at the shoulder). (7) A shirt's hem catches on a
  gathered waistband: draped as on the body, set outside the shorts afterwards.
- **The cook** (`make_mh_people.py` "MADE GARMENTS"; flags `--tiles=<dir>`, `--game=<file>`): game.json `"made": [{"blend",
  "tile", "kind", "palette"}]` brings the garments in beside the build's, of which only those in `"keep"` are still worn (the
  shoes); the body is then the whole one, and `"under": {"mi_body": [...]}` leaves out the skin our garments cover
  (`"under_out"`: how far outside, per inner material - 3 cm for the skin: only where the cloth lies close). A made tile
  goes into the wardrobe atlas as it is (prints.py writes the tiles' own form: the person's colour where alpha is 1, the
  garment's own colours where 0). New palettes `linen`, `sundress`, `apron`. An outfit is cooked as an identity of its own
  (`<who>_shirt`, `<who>_dress`, `<who>_waiter`: the same raw export, another `--game` file) - no engine change.
- **Atlas**: four tiles of 1024 (62 of 67 M texels now). A full wardrobe needs a second wardrobe atlas (a texture slot, the
  region's high bit or the tile's v > 1 to pick it - not built) or 512 tiles for small garments.
- **Cost** (measured, this PC): drafting + draping one garment on one body 15 s (apron) - 2 min (shirt on the heavy man;
  typical 1 min: 5 - 11 k triangles simulated at 1.4 - 1.5 cm for 140 - 160 frames), the cook ~40 s an identity with its
  face shapes. In the game a made garment is 1.6 - 6 k triangles at level 0, 0.5 - 1.5 k at level 1, 160 - 400 at level 2,
  as the bought ones (the cook's caps).
- **Open**: an outfit is an IDENTITY (its own skin tile, head and hair files again: fine for a trial, wasteful for a
  wardrobe - `P.bodies[build][outfit][lod]` already has the outfit axis; per-outfit body files + tint lines are the next
  step); the cast has 32 places; the collar is laid, not simulated, its points rough; no buttons / pockets as geometry
  (drawn in the tile); the apron has no ties at the back; garments are draped arms-out (draping arms-down tangles in the
  armpit); skirt weights are the body's, smoothed - legs come through a skirt in a long stride (the next step there is a
  few own joints or a run-time cloth); `assets/people_mh` in the repo is NOT changed by this work.

## Made garments, round 2: a fitted shirt, a bartender's apron, outfits as their own axis (2026-12-09, agent "cloth2")
The owner on round 1's sheet: "ok" - but the shirt was too boxy and the apron read as a skirt. This round: garments that
follow the body, and the first step from "an outfit is an identity" to "any body, any outfit".
- **Files** (`tools/character/garments/`): new `patterns/fitted_shirt.json`, `patterns/bar_apron.json`, `pose_sheet.py`
  (a garment in poses without the game + what goes through what), `wardrobe.json` (which outfits there are and who wears
  them - data) and `wardrobe.py` (sew / cook / sheet for all of it); `sew.py`, `prints.py` and the cook
  (`make_mh_people.py`) extended; engine `engine/mh_people.h` (Outfits), `state/people.h` (`mh_outfit_slot`),
  `player_body.cpp` (load, pick, draw). `make_outfits.sh` is round 1's trial and still runs.
- **The fitted shirt / blouse** - 10 pattern pieces (9 for a woman): two fronts, a back, two set-in short sleeves
  (simulated), a collar on a stand, a button placket, a chest pocket (men), two sleeve bands (laid). Chest ease 12 cm
  (round 1: 16), the side seams go in to the waist and out to the hip, the armhole sits 3.5 cm under the armpit, the
  shoulder seam ends half a centimetre beyond the shoulder point (round 1: 2 cm: a dropped shoulder), the sleeve cap is
  8 cm high (5: the sleeve stood off like a T-shirt's). A woman's draft (`female` is a measurement, 0 / 1) has the front
  wider than the back, the cross-front narrower, and a BUST DART from the side seam, as wide as 0.3 x (bust - underbust
  - 6 cm), 1 .. 2.8 cm (new measurement `underbust`); its points and its seam exist only for her (`"if": "female"` on an
  outline point or a panel, a seam's 4th entry). The neck's front point is ANCHORED to the body as the shoulder points are
  (`"anchor": "front"`): without it the cloth between the collar bones hung in a swag on every woman. Cloth: friction 2
  (6 held the folds of the sewing phase for good), bending 1.0, 90 frames of hanging. Variant `long` (sleeves to the
  wrist: `"variants"`, `--variant`) is drafted but NOT draped or looked at yet.
- **The bartender's apron** - 8 pieces: a 3 cm band pinned round the waist, a short apron in front (0.44 of the belt
  wide, 33 cm long, rounded corners), two tails of the tie that hang from the band at the back (all simulated), and laid
  on them a double pocket, two loops of a bow and a knot. What made round 1's a skirt: it was 0.62 of the belt wide, to
  the knee, in the shorts' colour and had nothing at the back.
- **New in `sew.py`**. (1) PATCHES: a panel with `"on": [host panels]` is drawn in its host's pattern coordinates and
  laid on the host's draped cloth, `"lift"` cm off it - placket, pocket, sleeve band, bow; never simulated, rides on the
  host; left out of the coarsest level. (2) A COLLAR ON A STAND (`"lay": "stand"`, `"stand": cm`): the pattern's y is the
  way from the neckline - up the neck to 7 mm off it, then folded over and down outside (rays from the neck's own axis,
  not nearest points: those snap to the shoulder); its faces all look away from the neck. (3) `"if"` (above).
  (4) `--over kit:<word>`: the build's OWN garment with that word in a material name as what the cloth lies over (a made
  shirt over bought trousers). (5) OUTSIDE WHAT IS WORN UNDER IT: after the drape every vertex of a trunk panel that has
  the under garment farther out on its line from the body's axis is set `over_mm` outside it - the nearest-point rule
  missed a hem that hangs free (the apron lay inside the shirt in patches). (6) VARIANTS and PRINTS as data:
  `"variants": {name: {"vars": {...}}}` (the garment is then `<pattern>_<variant>`), `"prints": {name: {...}}` - one
  mesh, a tile a print (`<garment>.<print>_c.png`); `prints.py` kinds `stripe` and `check` (the person's colour and
  white, along each panel's grain), `"overlays": "@<name>"` shares a list (the buttons). (7) The levels are thinned where
  the simulated cloth is (`_dec` group), not in a collar or a patch. `--lint` also drafts the pattern as a woman.
- **`pose_sheet.py`**: `blender -b --python tools/character/garments/pose_sheet.py -- <raw> <made dir> <out.png>
  <garment>[:<print>[:r,g,b]] ... [--close collar,ties]` - as made (front, side, back), arms hanging, arms up, sitting,
  bowing, close-ups; the body's whole skeleton, plain linear skinning. It prints per pose and garment the vertices inside
  the body, inside the garment under it, and the triangles stretched over 1.5 x.
- **Measured in the poses** (level 0, the five trial bodies): as made 4 - 14 of ~2 950 shirt vertices inside the body
  (9 - 17 mm), arms hanging 95 - 172 (the sleeve's underside against the trunk, 19 - 35 mm), arms up 23 - 56, sitting 99 -
  173, bowing 69 - 120; the cook's `"under"` rule leaves out the skin the shirt covers, so none of this shows as skin.
  Shirt over the made shorts 54 - 85 vertices inside, apron over the shirt 32 - 53: those triangles of the inner garment
  are left out by `"under"` too. STRETCH: arms hanging 49 - 140 of ~5 450 triangles over 1.5 x, arms up 486 - 718 (the
  armpit: the sleeve's under-seam between arm and trunk weights; a handful over 10 x), sitting 197 - 276 (the hem on
  the thighs; the apron 535 of 1 988: its lower half goes with the thighs), bowing 104 - 196. Seen in the sheets: the
  armpit holds with the arms up; sitting, the shirt's tail and the apron wrap the lap as any skinned garment's.
- **OUTFITS AS THEIR OWN AXIS**. Before: an identity's outfit was baked into its body files, and round 1 cooked another
  outfit as another IDENTITY (its own head and hair files, a place of the cast's 40 - 36 are taken). Now an identity has
  its first outfit, as ever, and up to `mhp::kMaxOutfits` (4) further ones: `make_mh_people.py ... --outfit=<name>
  --game=<file>` writes ONLY `mh_<who>_body_<name>_lod{0,1,2}.qchar` and enters the outfit in `mh_<who>.outfits`
  ("mhoutfits 1", "own <weight>", "outfit <name> <weight>" + that outfit's own "tint" lines). Head, hair, rig, skin tile,
  `cast.txt` and the shaders are untouched. The engine (`init_people`) loads them into the build's unused places of
  `bodies[build][outfit]` (`mh_outfit_slot`), `people_look` picks one by the weights and a hash of the person and the
  identity (`mhp::pick_outfit`; the same on every machine with the same folder - a look, not replicated: no protocol
  change) and takes the garment colours from the outfit's own tint lines; an outfit's colours hold for staff too (the
  bar's white and black are the outfit's). "own 0": the first outfit is never worn (Nadia). Missing files: weight 0.
  `VIBE_MH_OUTFIT=<k>` forces outfit k (0 the first) for pictures. Tests: `tests/test_mh_people.cpp` [mhpeople].
  THE FIT is per body at cook time: `wardrobe.py sew` drafts each garment of a wearer's outfit to that body's
  measurements and drapes it on it (kept in `$MADE/<outfit>/<garment>_<raw>.blend`, made again when the pattern or
  `sew.py` is newer; 80 - 100 s a shirt, 40 s shorts, 7 s the apron), `wardrobe.py cook` cooks it. COLOURS are data: a
  tinted tile + a palette (`PALETTES`: new `shirt` 9 colours, `bar_shirt`, `bar_apron`, `bar_shorts`, `mil_shirt`) - each
  person of the same identity draws one; PATTERNS are data: the print named in `wardrobe.json`.
  THE RAY-TRACED COPY is the outfit's own (`mh_outfit_rt_kind`: kinds after the builds', its level-2 body file): with the
  first outfit's copy a fitted shirt lay inside the loose T-shirt it replaces and was in its own shadow in patches in the
  sun. NOT yet: the capsules are the identity's first outfit's; a player body has only its first; an
  outfit made of garments that all lie on the bare body still needs one cook per identity (there is no garment that fits
  "every" body without a drape - the fit is per body by design).
- **The trial** (in the cooked COPY `mh_raw/_cooked/people_mh_cloth2`, tiles `_tiles_cloth2`; `assets/people_mh` of the
  repo is NOT changed): nadia `bar` (linen shorts + fitted blouse, print plain, white + the apron, black; own 0),
  cole_off and harper_off `shirt` (plain, `mil_shirt` colours, over their own cargo trousers and boots; half wear it),
  mateo `shirt` (stripe, over his own shorts), zuri `shirt` (check, over her own shorts). The OUTFIT RULE passes for all.
- **Atlas**: no second atlas needed. 5 new tiles (shirt plain / stripe / check and the shorts 1024, the apron 512:
  game.json made `"size"`): 61.3 of 67.1 M texels; `kMhMicroRect` still (0, 0, 1/16, 1/16). Room for 5 more tiles of
  1024; then a second wardrobe atlas (a texture slot; the region's high bit picks it) is due - not built.
- **Cost**: an outfit of an identity = three body files, 1.3 - 1.5 MB on disk (0.94 + 0.36 + 0.12), about 1.6 MB of
  video memory at level 0 (15 - 16 k vertices x 2 x 48 bytes + indices); nothing else is loaded again. Triangles, body
  file with every garment, levels 0 / 1 / 2: nadia `bar` 24 720 / 8 604 / 2 501 (her first outfit 22 315 / 8 081 / 2 481),
  the shirts 23.4 - 24.8 k / 7.7 - 8.8 k / 1.95 - 2.5 k. The shirt alone 5 250 - 5 590 / 1 450 - 1 500 / 393 - 400, the
  apron 1 988 / 599 / 180, the shorts 3 681 / 1 100 / 320 before the covered triangles are left out: the bought garments'
  caps (6 000 / 1 500 / 400). Draws a person: unchanged (body with every garment, head, hair).
- **Not good yet**: the collar's fall is laid by rule, not simulated - its back edge is a little uneven and the open
  front shows pleats on some bodies; a few triangles at the armpit stretch badly with the arms up (above); buttons and
  stitching are drawn in the tile; the long-sleeve variant is untried; the dart leaves a small pucker at its point on
  the large-busted bodies; in the game the shirt's lower hem follows the thighs when sitting; one outfit per body is
  draped over ONE set of under garments (`$MADE/<outfit>/`); no bib apron.

## Made garments, round 3: a real collar, the armpit, a bib apron, buttons (2026-12-09, agent "cloth3")
The owner on round 2: put them in, and fix the rest - the collar's back edge was ragged, the open front pleated with a dark
smudge, the armpit tore with the arms up, the sleeve's underside lay in the ribs with the arms hanging.
- **Files** (`tools/character/garments/`): `sew.py` (most of this round), `patterns/fitted_shirt.json` (ring, collar, armpits,
  variants `rolled` and `long`, buttons), new `patterns/bib_apron.json`, `wardrobe.json` / `wardrobe.py` (a garment's
  `"variant"`, outfits `bar_bib` and `shirt_rolled`), `pose_sheet.py` (`--close armpit`). No engine change, no shader change.
- **THE RAGGED COLLAR'S CAUSE** (and round 2's "uneven back edge", and the smudge at the open front): the finish sets every
  vertex "no closer to the skin than the gap" - against the BODY's mesh alone. That mesh ends in an open rim at the base
  of the neck, under the head mesh's skin. A collar vertex beside the neck has that buried rim as its nearest point of
  the body, reads as "inside" it, and was set ONTO the rim - under the skin, a few centimetres from where it was laid.
  The fall's edge zigzagged, single triangles of it dived into the shirt, and at the open front skin showed between the
  collar's ends (the brown patch: skin in shade, not a shadow fault and not an inside face). Now every skin test in the
  finish asks the body and the head TOGETHER and takes the nearer (`skin_sd`; `tree_head`): the gap pass, the crumple
  pass, the armpits, the hanging-arms pass, the pass after the smoothing.
- **The collar** (`"lay": "stand"`, rewritten): a GRID over (the way along the neckline, the way from it) instead of a
  nearest point per vertex. A column every 4 mm of neckline: its seam point, its direction away from the neck's axis, the
  stand up the neck to 7 mm off it (never out past the neckline, `stand` cm high at the back and the sides and
  `stand_front` of that at the centre front), then the fall MARCHED down that column's plane - over the fold, then along
  the cloth and the body `fall_off_mm` off them (a step goes along the surface and is then set off it; set off first and
  made whole again, a column stalled where the chest slopes forward), never in through its own stand, and at the front
  ends out to the side (`spread`: the points lie apart on the fronts). The grid is evened out along the neckline (less
  toward the front ends, where the columns fan out), set clear of the cloth as an envelope (a point moves at least as far
  as the mean of the columns round it), and a vertex takes its place from it. Every vertex of the collar takes the SKIN
  WEIGHTS of the seam point it stands over (nearest points gave the fall a clavicle here and the spine there).
  Laid panels (collar, strap, patches) are left alone by the later passes that even cloth out.
- **The neck ring** (`"ring": "front" | "back"` on the neckline's edges; pattern keys `ring_off_mm`, `neck_smooth`,
  `neck_unfold`). Round 2 anchored two corners; the neckline hung in a swag between them, the fronts pleated under it.
  Now the WHOLE neckline is led, as the seams close, to a ring round the neck's base and held there: from the shoulder's
  high point (the `top` rule at `nk_w`) to the centre front / the nape at the PATTERN'S heights (new measurements `nk_w`,
  `z_nk`; the pattern draws `y_hps = z_nk`, the centre front 6.5 cm under it). `ring_curve`: rays from a point inside the
  neck through the skin, their slope going from the one that meets the shoulder point to the one that meets the centre
  line (a cone; a plane through the shoulder points cuts 12 cm wide of the neck - the collar bones lie in it). Then "ROUND
  THE NECK": the cloth within `neck_smooth` cm of the ring is evened out - how far it stands off the body, not where it
  lies along it (so the print stays; a few free passes first take folds out) - and seams the simulation left open are
  closed before anything is laid on the cloth.
  The neck's base is a saddle: no flat pattern has both the ring's length and its heights. Tried, in this order, and why
  each went: a neck drafted to the ring's LENGTH (the front pulled up into a dent under the top button, the back into a
  tent between the shoulder blades); the same with the hem let down (a cowl); a ring only set after the drape (the pleats
  stay); heights true and the edge left 25 - 60 % short (it is stretched along the ring, which shows nowhere - it is under
  the collar - but the cloth round it is pulled onto the skin: hence "ROUND THE NECK"). The last is what is in.
- **The armpit** - three causes, three fixes. (1) TOO MANY JOINTS: the body's skin hangs on twist and corrective joints
  too; the game keeps four a vertex, and a cloth vertex between trunk and arm spread over seven kept another four than
  its neighbour. Every joint is folded into the nearest of the main chain above it before the weights are evened out
  (spine, neck, clavicle, upper arm, forearm, hand, thigh, calf, foot - cloth does not need the twist). (2) ONE NEAREST
  POINT: a sleeve vertex that hung nearer the ribs took the trunk's weights and its neighbour the arm's. Weights are now a
  FIELD: the mean of the 24 body vertices round the cloth vertex, each by how little farther it is than the nearest; round
  the underarm points (`"armpits"`) evened out a further 30 passes. (3) CRUMPLES: the sleeve's cap eased into the armhole
  lies folded, 13 mm edges 2 mm long; any move unfolds them and reads as "stretched 15 x". Where an edge is under 0.4 of
  its pattern length the cloth is evened out (`"uncrumple"`, on by default) and round the underarm points 16 more passes.
  The armhole is 3 cm under the armpit (3.5).
- **Arms hanging** (`"hang_fix": degrees`): the garment and the body are taken to that pose by their own weights, what is
  closer to the body there than the gap is set outside it (the move shared with the cloth round it), and the garment is
  taken back. Draping with the arms lower was not needed.
- **Buttons as geometry** (`"button_geo"`): every button of an overlay list becomes an 8-sided disc with a rim, a patch on
  the fronts, in the nearest level only (22 triangles each; 154 on a shirt); its uv is its place in the placket's cell, so
  the tile's drawn button lies on it, and it is put at the same share of the placket as the reference draft has it (the
  tile is drawn once, for the reference body). Farther levels show the drawn button.
- **The bib apron** (`bib_apron.json`): the bar apron's pinned band, tails and bow; an apron to mid thigh; a bib from the
  band to the upper chest whose top corners are anchored on the body; and a NECK STRAP laid along a path (`"lay": "path"`,
  `"from"` / `"to"`): from one corner over the shoulder beside the neck, round the back of the neck and down to the other,
  over the shirt and its collar (what is worn under it is read from `--over`).
- **Sleeves**: variant `rolled` (to above the elbow with a 4.5 cm band) drapes and is worn. Variant `long` (to the wrist,
  6 cm cuff) is DRAFTED AND DRAPED BUT NOT USABLE: the cast's arms are made bent about 35 degrees at the elbow, and between
  the elbow and the cuff the sleeve closes over the forearm instead of round it. Done for it and kept: the sleeve is laid
  round the arm's two lines (`Frame.lower`), every row on a circle of its own width (`"taper"`), the whole cuff pinned on
  the wrist (`anchor_cm` / `anchor_up` are expressions now; new measurement `forearm`). What it still needs: the under-arm
  seam closed in the pattern (a tube laid round the arm, no seam to sew there) or the arm straightened for the drape.
  (2026-12-10, agent "left": the arm is straightened for the drape now - "Leftovers" below; outfit `shirt_long`.)
- **`sew.py` besides**: `SEW_CACHE=<file.npy>` keeps the simulated cloth for work on the finish; `SEW_DEBUG` prints the
  collar's columns and how far its fall lies off the cloth after each pass; `"taper"`, `"seg1"`, `"uv_of"`, `"level0"`
  on panels; "outside what is worn under it" runs again after the passes that even cloth out (a hem went back in under
  the shorts' band).
- **Measured** (pose_sheet.py, level 0, round 2 -> round 3; nadia, cole, harper, mateo, zuri):
  vertices in the body, arms hanging 138 / 153 / 172 / 95 / 172 -> 48 / 31 / 50 / 25 / 43 (deepest 19 - 35 mm -> 15 - 26);
  triangles over 1.5 x, arms hanging 60 / 140 / 49 / 82 / 93 -> 14 / 33 / 11 / 17 / 28; arms up (105 degrees over the made
  pose) 486 / 718 / 499 / 487 / 597 -> 376 / 461 / 386 / 477 / 396, the worst 31 / 19 / 16 / 34 / 22 x -> 6.8 / 8.6 / 11.5 /
  9.9 / 10.0 x. What is left with the arms up is the turn itself: an edge between a vertex that goes with the arm and one
  that stays grows by 1.6 x its distance from the shoulder joint whatever the weights - the body's own skin does it too.
  WORSE: as made 12 - 30 vertices lie in the body (round 2: 4 - 14; up to 20 mm) - the price of the passes that even cloth
  out; the cook's `"under"` rule leaves the skin under the shirt out, so it does not show.
- **The outfits now** (the cooked COPY `mh_raw/_cooked/people_mh_cloth3`, tiles `_tiles_cloth3`): the five of round 2
  cooked again with the fixed shirt; nadia has a second further outfit `bar_bib` (shorts, blouse, bib apron; weights own 0,
  bar 1, bar_bib 0.5 - one bartender, so the hash picks ONE of the two for good); walter has `shirt_rolled` (rolled
  sleeves, palette `shirt`, over his own trousers; own 1, outfit 0: cooked, NOT worn - see "Not good yet"). Shirt at level 0 / 1 / 2: 5 520 - 5 690 / 1 500 / 400
  triangles with the buttons; the bib apron 2 990 / 800 / 240. Two new tiles (fitted_shirt_rolled.plain 1024, bib_apron
  512): the wardrobe atlas is at 65.7 of 67.1 M texels - ONE more 1024 tile fits; the second wardrobe atlas is due.
- **Cooked with sway** (main's 9c493ba9; no `--no-sway`): every outfit here has its `mh_<who>_body_<outfit>.sway` - the shirt's
  tail is a free hem (8 chains, 10 - 11 bones, 400 - 500 free vertices, the longest 15 - 16 cm), the bib apron a skirt
  below 0.99 m (6 chains, 10 bones, 854 vertices), the shorts rigid. The cook finds this by its own rules from the mesh;
  nothing in the patterns says it yet.
- **For secondary motion** (the "sway" work): FREE - the shirt's tail (below the waist; the cook's weights there are the
  pelvis's and the thighs'), a short sleeve's hem and band, the apron's skirt below the band (both aprons), the tie's two
  tails and the bow's loops, the collar's points (a little). HELD - the collar's stand and fall along the neckline, the
  yoke and shoulders, the armhole, the placket and buttons, the chest pocket, the aprons' band, the bib's top edge and the
  neck strap, the shorts' waistband.
- **A player body with further outfits** - not built; it is not a small change. A player's look is `people_mh_player_look`
  (first outfit, fixed colours); another outfit needs (1) a setting and a place in the menu, (2) the choice sent to the
  other machines with the player's state (a protocol bump - an NPC's outfit is a hash, a player's is a choice), (3)
  outfits cooked for the two player identities (`mh0_man`, `mh1_woman` have none), (4) a look at the first-person arms
  (a sleeve's band at the eye).
- **Not good yet**: IN THE GAME walter's rolled shirt shows a hand's width of skin on both shoulders beside the collar when
  he shrugs in a laugh (the cloth there lies 6 mm off the skin and its weights are not the skin's; a few specks at the
  same place on cole) - why the cook's `"under"` rule keeps that skin was not found; his outfit's weight is 0 until it is.
  On the bartender's back the shirt is streaked dark in the bar's shade (not looked into: the traced copy is the
  coarsest level and the shirt now lies closer to the body). The long sleeve (above); the shirt hugs a muscular back and chest round the neck (the range of "ROUND
  THE NECK" stands 6 - 17 mm off the skin: the hollow between the shoulder blades shows through); the top button is drawn
  a little tall where the cloth was unfolded; a fold over the apron's band on the bartender's belly; the armhole seam is
  2 - 3 cm open after the drape on the women (the ring draws the shoulder seam's end in; closed by the weld); arms up
  the armpit still stretches (above); the strap lies ON the collar at the nape, not under it; sitting, the tail and the
  aprons still go with the thighs. On this PC a stray folder `C:\192.168.2.74` (a copy of `assets`, 2.1 GB, a mistyped
  network path) could not be removed by the agent: delete it by hand.

## MetaHuman soldiers; the garrison off duty; a mostly caucasian cast (2026-12-08, agent "army")
The owner: "lots of army men", the service station's bar guests as off-duty military men and women, and "keep most people
caucasian". Soldiers were the last people on the old MakeHuman body; now a soldier is a MetaHuman in uniform when the
cast has identities for the place **`army`**, and the same faces out of uniform are the place **`offduty`**.
- **Places** (`engine/mh_people.h`): `kArmy` 64, `kOffDuty` 128 (rig "places army" / "places offduty"); nobody else is given
  these faces and they are given nobody else's. `kMaxIds` 32 -> **40** (the cast is 36 identities: 23 + six soldiers in two
  outfits each + the player's own, below).
- **Who** (`player_body.cpp people_look`, "THE SOLDIERS" in the MetaHuman block - four lines after the picks of the others):
  `Dress::Soldier` (guards, the runners on the road) takes an `army` identity, `Dress::Garrison` (barracks dress: the
  airfield's desks, crews, pilots, the squad at physical training, the police car's officer - and now most of the service
  station's guests) an `offduty` one, of the person's sex, ALWAYS when `people_mh` is above 0. No such identity of that
  sex (no files, a public clone): the soldier stays the MakeHuman soldier in his kit, the garrison is drawn as before
  (half of them a technician's or a civilian's identity). Medics and quarry workers keep the MakeHuman bodies. The
  player's own soldier body, the first-person arms and the weapons are untouched.
- **The station's guests** (`npc/npc_impl.h dressed()`): four locals in five and a traveller in three are `Garrison` (one in
  five of both before). The look byte is the host's and goes over the wire as it always did: no protocol change.
- **One person, two outfits, one skin tile**: an outfit is still an identity (its own body files), but game.json
  `"skin_of": "<who>"` gives it no tile in the skin atlas - `cast.txt` has a third column, `mh <identity> <who> <tile>`
  (`g_mh_tile`; the look block's row 0 a is the TILE now, the shader is unchanged; a line without it: the identity's own
  number, as before). The head files and face shapes of the two are the same bytes twice (not shared on the GPU: open).
- **The uniform** (cook, `tools/character/make_mh_people.py`; the UE side dresses the soldier in the kit's zip jacket over a
  T-shirt, cargo trousers and boots):
  - game.json `"paint": {"<part of a material name>": "camo"}`: the garment's tile is the game's woodland pattern
    (`woodland_camo`, the same four colours and blob sizes as the MakeHuman soldier's suit - make_soldier.py) over the
    garment's own folds and occlusion; trims (zipper, buttons) keep their colour ("none" for a part that stays as made).
    The painted tile is a wardrobe tile of its own (`g_<picture>_<sig>_camo`), kind own: shared by every soldier.
  - game.json `"uniform": true` -> **`tools/character/mh_kit.py`**: the vest with its pouches and the helmet are the ones
    the game's soldier has always worn, read out of the game's own files (`soldier_fp_lod1/2.qchar` - the region-8 part
    on the atlas' vest tile -, `people_helmet.qchar` / `_lod1`, `soldier_atlas.jpg`), which are in the canonical rest pose
    the MetaHuman body files are written in, with canonical joint weights. The vest: every vertex moved with its joints
    (this person's rest joints less the soldier's), then along the nearest surface's normal of THIS body - skin and
    garments of the level just written - until it stands as far off as it did on the soldier; the moves smoothed over
    the vest's own mesh (a pouch moves as one); what is still nearer than 5 mm pushed out. The helmet: an affine fit of
    the soldier's skull above the ears onto this one's (width, height, depth). Both are appended to the body file (one
    draw, region own), their pictures one wardrobe tile (`kit_<hash>`: vest in the top three quarters, helmet below).
    Levels: vest 11.1 k / 3.3 k / 3.3 k triangles, helmet 21.7 k / 1.2 k / 1.2 k (the game's own helmet levels).
  - Hair under the helmet: a hair triangle whose three corners the helmet covers (a ray from the head's middle through
    the corner meets the helmet) is left out of the hair file; a pony tail or a bun below the rim stays. A hair file
    with nothing left is not written.
- **Off duty**: game.json `"palette": {"top": "mil_tee"}` - the tinted T-shirt / tank top in olive, tan, grey, black, sand
  (`PALETTES`); cargo trousers or jeans in their usual palettes; boots; buzz cuts are painted on the skin as for every
  short groom, the women a low pony tail and a pixie cut.
- **The wardrobe atlas is pruned**: every cook notes the tiles its files point at (`<tiles>/used_<who>.json`) and the
  export it was made from (`raw.json`: `mh_face_shapes.py --all` reads it - two exports may end in the same name now);
  `--pack --prune` drops the tiles nobody of the cast wears any more (the replaced people's hair, eyes, garments).
- **The cast's mix** (`mh_project/cast.md`, outside the repo): eight identities were replaced, number, place, outfit
  and body measurements kept - 6 sunita -> sanne, 7 isaiah, 10 lani -> lena, 11 omari -> oscar, 12 tuya -> tessa, 15 dominic,
  18 jorge -> jurgen, 19 etta. A new face is a MIX of the face model's coefficients of two presets
  (`mh_project/scripts/mh_make.py` step create: `face_blend`, `get/set_face_model_coefficients`) with skin settings of its
  own (`skin`: the creator's u / v), other hair and hair colour. The six soldiers likewise (one is a preset as made).
- **Dog tags** (game.json `"dogtags": true`, the off-duty identities; `mh_kit.py dogtags`): a chain round the collar and down
  the chest with two steel tags, made by rays onto the body file just written (from above for the back and the sides,
  from the front for the chest), rigid on the upper spine, 168 triangles in the two nearer levels; its steel is a patch
  of the kit's tile.
- **One garment tile whatever the body** (`garment_tile`): the kits name a garment's picture by the body type it was fitted
  to (`f_med_nrw_...`, `m_ovw_...`) or by its size (`..._Size12_...`); the uv layout is the same (two types' islands cover
  the same texels within 1 %, the sizes' exactly), so the key drops that part: the wardrobe atlas held the same tank top
  three times. With the prune: 60.4 -> 57.1 of 67.1 M texels with 12 more identities in (camouflage jacket and trousers,
  the kit, the micro tile included).
- **The skin normal atlas' alpha** (2026-12-09, for people.glsl's skin specular): the export's specular (`SRMF` r, mean 0.60
  on every identity) x 0.5 / 0.6, so 0.5 is a normal skin highlight; blue stays the export's roughness (`SRMF` g). The
  export has no cavity map of the person (`SRMF` b is empty, its alpha a mask with eyes and lips cut out).
  **The micro tile**: the kit's tiling skin micro normal as wardrobe tile `skin_micro` (512; 256 texels in the normal
  atlas, rg +y up, no gutter); the pack's log prints its rect - `kMhMicroRect = vec4(0.0, 0.0, 0.0625, 0.0625)`.
- **How many soldiers** (unchanged counts - a change of agent numbers would need a protocol bump): 12 runners on the
  road, a guard on all but one of each site's "guard" spots (airfield gate 5, launch site gate 5, power station 21), so
  ~43 in uniform; in barracks dress (off duty) the airfield's and the power station's desks, crews and pilots, the PT
  squad (7), and now ~11 of the service station's 14 locals and a third of the travellers.
- **Cost** (RTX 4080, 1280 x 720, day; before = the MakeHuman soldiers, the cast of 23): the airfield gate with three
  guards in view, GPU passes' sum 7.31 ms before, 7.37 after; the same gate from 22 m (the far level) 6.93; the diner's bar 8.2 before, 8.0 after; the
  squad of six runners close by 9.5 (no before: the camera rides with them). GPU memory: the
  people's meshes 203.5 -> 268.1 MB (12 identities' body / head / hair files; a uniformed body file's nearest level
  carries the helmet's 21.7 k triangles - 1.5 MB each), face shapes 44.2 -> 62.3 MB (the six soldiers' heads are loaded
  twice, once per outfit), the skin atlas 8192 x 6144 -> 8192 x 8192 (two textures, BC7 with mips: 134 -> 179 MB), the
  wardrobe atlas unchanged in size. Triangles of a soldier: 60 k / 12.6 k / 6.8 k at the three levels (the MakeHuman
  soldier with helmet and head: 77 k / 27 k / 9.3 k).
- **Recook** (everybody, after any change of the cook): each identity `make_mh_people.py <raw> <who> <out> --no-pack
  --no-face`, `--pack --prune`, then `mh_face_shapes.py --all <raw root> <out>`. An empty `wardrobe.json` packs the atlas
  afresh (every identity must then be cooked again: the files hold the tiles' places).
- **Open**: the head files and face shapes of a soldier's two outfits are loaded twice (+18 MB; sharing them needs the
  face-shape tables keyed by file, not by identity); the uniform's helmet at the nearest level is the game's 21.7 k
  triangle one; women's hair under the helmet is cut by rays, a few card ends may show at the rim; the dog tags are
  rigid on the upper spine (they do not swing); the micro tile has no gutter; the player's own soldier body and
  the first-person arms are still the MakeHuman soldier's; medics and quarry workers too.
- **The player out of uniform: identity "hero"** (2026-12-09, the owner: "our character without helmet and a nice face and
  hair ... sleeve and jeans. We are a soldier that is not yet in the barracks"). A cast identity of its own, `places player`
  (`mhp::kPlayer`: no place of the NPC world, so nobody walks around with the player's face): a fit man in his late
  twenties (two presets' faces mixed), short brown hair, stubble painted, a long-sleeved knit top (tinted: the player's
  olive), blue jeans, boots. **`player_mh` 1 is this identity** (`player_mh_build`: the identity with `places player`; a cast
  without one: the cast's first man, as before), 0 stays the soldier in kit and helmet, 2 the woman; **the default of a new
  settings file is 1** (`settings_types.h`; without the MetaHuman files the soldier as always; a settings file that says
  `player_mh = 0` keeps the soldier - set it to 1). The first-person arms, the third-person body, the corpse, the seats
  and the talk scene take the body by `player_build_` as they did for the man. The wire still carries the CHOICE (0 / 1 /
  2, `PlayerState::body`: 1 a man, 2 a woman - by the identity's sex), not the identity: no protocol change, and a machine
  with an older cast draws its own first man. Menu "Controls": "The soldier (kit and helmet)", "The soldier out of
  uniform", "MetaHuman woman". Pictures `build/trshot/army_hero_*.png`.
## MetaHuman hair close up: the scalp under the cards, calm strands, brows; the bartender made again (2026-12-09, agent "nadia2")
The owner chose a YOUNG bartender (early twenties, long brown hair), and the lighting's owner listed three flaws on her: hair
that reads glossy / wet, a harsh hairline, a stippled dark patch on the side of her top. All of it is the cook
(`tools/character/make_mh_people.py`) and the cast list outside the repo; no engine or shader file changed.
- **What made her read older** (identity 22, `mh_project/cast.json`): the face was the preset as made (a broad, flat face
  with small eyes and hardly any brows), the hair a short pale pony tail pulled off a high bare forehead with a hard edge,
  the make-up a liner and a strong blush. Now: a new face - two presets' face-model coefficients mixed 55 / 45 (the army
  round's `face_blend`), the first one's young skin as made, green eyes -, a little make-up (`mh_make.py` step create has a
  new key `"makeup"`: thin liner at 0.35, natural lips at 0.12, blush 0.18, no foundation - a foundation with the preset's
  concealer left pale patches under the eyes), brown hair (melanin 0.8), the low pony tail made LONG (below), fitted tank
  top, shorts, sneakers (the bar staff's white over dark as before). Identity, name, place `bartender` and the height the
  game draws her at (`eye_m` 1.636: her spot at the counter and the talk's camera were fitted to it) are unchanged, so
  the game side needs nothing; her face shapes are baked again (`.qfm` levels 0 / 1).
- **THE SCALP UNDER THE HAIR** (every identity with hair cards; `scalp_under_cards`, `paint_hair`). The engine the grooms are
  made for draws strands over the cards and shades the scalp; here the cards stood on bare skin. Two things came of that:
  the hairline was a row of card tops on a pale forehead, and where a short cut's cards are thin - the temples and the
  sides over the ears of the player's own body (identity 35) - the skin showed as a bald patch. Now the head picture is
  painted where the cards are: a head vertex near a card vertex is under hair (full within 4 mm, none past 13 - a first try
  with 1.4 - 2.2 cm drew a band of stubble on the forehead below the cards; inside a widened hairline
  region: not the face, not the ears, not a long groom's locks on the neck), holes smaller than ~2.5 cm closed, then the
  hair's colour over 85 % of the skin with the broken edge a buzz cut's paint has. The cards' ROOTS thin out over their
  first sixth (`make_hair_tile root_fade`, scalp hair only), so the hairline is the paint's soft edge with thin roots over
  it. game.json `"scalp": 0` turns it off for a person.
- **Glossy, wet hair: what it was, what the cook can do, what it cannot.** The cook gives the hair shading ONE input, the
  strand's direction (normal atlas rg). It came from each wisp's own structure: neighbouring wisps up to 45 degrees apart,
  and the strand highlight is a narrow band about that direction - pixel by pixel a wisp caught the lamp or did not:
  glitter. Now the direction is half the wisp's own, half the card's axis, smoothed across the wisps (`HAIR_DIR_OWN` 0.5):
  one soft band along the lock. **Not in the cook's reach**: the hair's roughness and the strength of its highlight. The
  normal atlas' blue (0.4 for hair) is never read - `deferred_lighting.frag` sets `kPeopleHairRough` (0.42,
  `people_gbuf.glsl`) for material 9 because the G-buffer's roughness channel carries the strand's direction; the white
  cuticle lobe and the through-light lobe of `people_light.glsl people_hair_spec` have no per-hair scale. With the sun
  behind a head its crown is still a bright pale sheen on brown hair (the light through single strands counted as if
  no head were behind them). Raising the roughness alone is not the cure: tried at 0.60, the sheen spreads over the
  whole head and brown hair reads golden (`build/trshot/nadia2_hair_rough_042_vs_060_test.png`); the lobes want less
  energy on a full head of cards. That part is the lighting's.
- **Brows** (`"brow_paint"`, default 0.5): a brow's cards are a few dozen single hairs; dithered at a talk's distance they
  were a scribbled outline round bare skin. The skin under them takes the brow's colour as an even shade.
- **A longer pony tail** (game.json `"tail": {"y", "z", "k", "lean"}`, `longer_tail`): the cards behind y and below z (the
  tie, in the export's metres) hang k times as far below the tie and lean back with the drop, every level and the far
  helmet. Nadia: 1.8 times, to between the shoulder blades. Rigid on the head as all hair is.
- **The stippled dark patch on the side of her top is not the cook.** The garments are not dithered (a tinted garment's
  alpha is the share of the person's colour; the tank top's tile is plain), the build cuts the skin under the top away,
  and nothing of the trousers reaches there. It is the SHADE of her own arm from the lamp over the counter (and from the
  sun outdoors), cast by the body's ray-traced copy: one ray a pixel, hard-edged where the arm is close, a stipple where
  it widens, and nothing filters it on cloth as the skin blur does on skin; under the roof the shaded cloth has only the
  dim blue ambient left, so the patch reads navy on white. `VIBE_NO_BODY_RT=1` takes it away (the same frame with and without:
  `build/trshot/nadia2_top_side_shade_rt_on_off.png`). The lighting's.
- **Recook**: everybody was cooked again and the face shapes baked again (`mh_face_shapes.py --all`), but the scalp, the
  brows and the hair tiles live in the ATLASES: of the 462 cooked files only the four atlases (`mh_skin_c/_n.png`,
  `mh_wardrobe_c/_n.png`) and Nadia's own twelve (rig, body / head / hair levels, two `.qfm`) differ from before - every
  other mesh and `.qfm` came out byte for byte the same. The pack pruned two wardrobe tiles (the old bartender's eyes
  and lashes): 56.8 of 67.1 M texels. Pictures `build/trshot/nadia2_*.png`.
- **Open**: the hair's highlight (above); long loose hair for her would stand off the back when she bows (rigid hair) -
  hence the tail; the scalp paint is one density for every groom (a receding style keeps its bare places only where no
  card is within reach); brows' paint was looked at on three people; the face camera hook (`VIBE_FACE_CAM`) and
  `VIBE_NPC_CAM` miss the head of the smaller women when `VIBE_MH_ID` gives everybody their identity (seen with 3).

## Hair paint only where hair grows: card roots, the brows per texel, THE PAINT RULE (2026-12-09, agent "hairfix")
The scalp and brow paint of the section above landed on skin that grows no hair. Only the cook changed
(`tools/character/make_mh_people.py`); of the cooked files only the two skin atlases (`mh_skin_c.png`, `mh_skin_n.png`).
- **What was wrong** (measured on the head pictures of the cast, paint = the picture against the one before the paint):
  - *The scalp paint took every card vertex.* A head vertex within 1 cm of ANY card vertex counted as under hair, inside a
    zone 2 cm wider than a buzz cut's hairline. A lock's LENGTH lies within a centimetre of skin that grows nothing: under
    the four layered bobs the paint ran down the side of the neck behind the jaw (51 - 63 thousand texels each of
    1 M), under the long straight hair and the curly bob down the nape, and on some men's foreheads it stood as loose
    patches below the hairline where a fringe's tips touch the skin.
  - *The brow shade was worked out per VERTEX of the head.* The head's triangles there are 5 - 8 mm wide, so a brow a few
    mm high became a blob over the upper lid, and for the men with heavy brows one bar across the nose's bridge.
  - Against today's zones 24 of the 25 identities with hair cards had paint outside them (8 texels on one, 11 thousand on
    the worst); the audit is `painted before & not a zone` over the `--paint-mask` maps.
- **The picture that started it** (`build/trshot/hairlit_backlit_crop_pair.png`: identity 1, the bob, the sun behind
  her) shows two things, and NEITHER is the paint. Her head picture had 8 texels of paint outside today's zones, at the
  hairline - nothing on a cheek or the jaw; the hair files and the wardrobe atlas (the hair tiles) are byte for byte what
  they were before the paint came. *One side of the hair pale, the other dark*: it is the same hair in the sun and out
  of it. Her hair is a mid brown (melanin 0.72: linear 0.10 / 0.05 / 0.01), which the sun turns straw-coloured and shade
  leaves near black, and between the two there is no soft step: `people_hair_through` (people_light.glsl) is
  exp(-32 (-N.L)) on the SHELL's normal - 4 % of the sun 6 degrees past the terminator - and a side parting is a ridge of
  the shell, so the line runs along the parting. With the sun turned to her left or right the pale half changes sides
  (`build/trshot/hairfix_sun_from_side_bodyrt_on_off.png`); `VIBE_PEOPLE_FLAT=1` gives the hair another look altogether
  (`build/trshot/hairfix_backlit_default_nobodyrt_flat.png`); `VIBE_NO_BODY_RT=1` changes nothing in it. The lighting's:
  a wider step into the shade for hair, and shaded hair not that much darker than lit hair. *The dark smear over the
  cheek and jaw* was NOT reproduced here (six views of her, the sun from four sides, with and without the traced
  bodies) and its cause is open: not paint (above); a lock's traced shadow or the skin blur at the hair's edge are the
  candidates - the lighting's owner has the view it shows in.
- **The scalp now** (`scalp_under_cards`): paint = under cards at all (as before) x NEAR A CARD'S ROOT x the scalp's zone.
  A card is its own piece of the mesh and its strands run down the atlas, so a vertex's place from root to tip is its v
  within its piece (`card_roots`: pieces by flooding the edges); the first 30 % is the root. Full paint within 6 mm of a
  root vertex, none past 14, holes of ~2.5 cm closed as before. The cook checks that the uv's top IS the root (the roots
  stand 7 - 12 mm off the head, the tips 10 - 50; were it the other way round it takes the other end and says so).
  `scalp_zone` is anatomy only: the buzz cut's line widened 2 cm at the forehead and the temples (grooms' hairlines
  differ - the roots draw the real one), 1 cm at the nape and behind the ears, never the ears.
- **The brows now** (`brow_under_cards`): per TEXEL. `head_draw` draws any per-vertex value into the head picture
  (`head_mask` is built on it); with the vertices' own places it gives each texel its place on the head (`head_pos`), and
  the shade is that texel's distance to the brow cards' vertices, edge middles and face centres (full within 1.3 mm, none
  past 3.7). Only inside `brow_zone`: the face's front, 3 mm - 7.5 cm from the middle line, above the upper lid (6 - 8 mm
  over the eyes' middle, coming down to the eyes' height at the temple, where a brow's tail ends), below 5 cm. The log
  says what share of the brow cards lies inside the zone (93 - 100 % for the cast) and warns under 85 %.
- **THE PAINT RULE** (an automatic check in every cook, as the outfit rule is): after all painting - buzz cut, stubble,
  scalp, brows - the head picture is compared with what it was before. A texel a triangle of the head covers that changed
  outside every zone in use (`PAINT_ZONES`: `scalp_fn`, `beard_fn`, `scalp_zone`, `brow_zone` - anatomy of the head,
  nothing of the groom's cards in them; 2 texels of slack) is paint where it must not be: the cook prints
  `PAINT RULE: ...`, exits with 4 and writes no files. The log's line `paint rule: <n> texels painted, 0 outside the zones
  hair grows in` is there for everybody. `--paint-mask=<file.npy>` writes the map (1 painted, 2 painted outside, +4 a
  zone) - the sheet `build/trshot/hairfix_heads_paint_sheet.png` is made from those (every head picture: the master, its
  paint in red, the fixed one with the paint taken away in blue, the fixed picture).
- **What the rule does not see**: paint inside a zone that is still wrong for a groom (a zone is anatomy, 1 - 2 cm wide of
  the buzz cut's hairline); the normal picture's grain (only colour is compared); a head whose proportions put the zones'
  fixed distances from the eyes in the wrong place (the cast's 30 heads were looked at on the sheet).
- **Recook**: the 30 identities with a skin tile were cooked again (`--no-face`), the atlases packed. Every mesh comes out
  byte for byte as before; mind that a cook with `--no-face` leaves the head files WITHOUT the mouth's depth in the
  normals (mh_face_shapes.py step 4), so the face step must run after it - and running it a second time on a head file
  changes the `.qfm` (the normals it reads are no longer unit length): the `.qfm` of the master were kept.
  The paint lives in the skin TILES (`<raw root>/_tiles/skin_<who>_c.npy`, `_n.npy`, 30 people): a later `--pack` builds
  the atlases from those. In the game four people were looked at, master against fixed
  (`build/trshot/hairfix_faces_before_after.png`); the rule's failing branch (exit 4) was not exercised - nobody breaks it.

## Skin through clothes: measured in the cook, cut, pushed and carried with the cloth (2026-12-10, agent "clip")
The owner: "skin of NPCs is sometimes coming through the clothing - can we prevent that?" Made systematic: a check that
poses every cooked body through the game's own clips, and three cook rules for every person, outfit and level. No engine,
shader, format or network change: only the body files (`mh_<who>_body[_<outfit>]_lod{0,1,2}.qchar`, their `.sway`) change.
- **THE CHECK** (`tools/character/clip_check.py`; Blender's python for its BVH; `blender -b --python
  tools/character/clip_check.py -- <cooked dir> [<who>[@<outfit>]] [--lods=0,1,2] [--detail] [--picture=<png> --pose=<clip@t>]`).
  Everything comes from the COOKED files - what the game draws: the vertices and their four joints, the rig's extra joints
  (`engine/mh_people.cpp extra_rows` ported: twist shares, slerps), the spring bones of loose cloth in their rigid mode
  (`engine/sway.cpp targets / write_rows` ported). The poses: **`tools/character/clip_poses.txt`** - 72 moments of 30 of the
  game's clips (walking, brisk, hands in pockets, sprint, run start, sitting, sitting down, the bar stool, the table, leaning
  on the counter, the bar's talk, the till, mixing, stretching, the overhead clap, jumping jacks, waving, bowing, picking up,
  the group's talk and laugh, two shrugs, crossed arms, the phone, a handshake, driving) as the canonical skeleton's model
  turns and places, written by `vibe_animbench <asset> poses <out>` (`tools/anim/bench_main.cpp clip_poses`; make it again
  when the clips change), plus the rest pose. A pose goes on the person's own joints as `body_push_pose` does; `build_fit`'s
  corrections (feet, held hands, the arm round the trunk) are left out - they move skin and cloth alike.
  THROUGH: a body-skin vertex (region 17) within 4 cm of a garment at rest that, posed, has no garment over it (a ray out
  along its normal, 3 cm) but one BEHIND it (a ray in, 1.5 cm, more than 0.5 mm deep) facing the same way, whose triangle
  lay within 8 cm of it at rest (not the other arm's sleeve the arm went into). The number of a file: vertices through in ANY
  pose, and the worst single pose. The HEAD's skin of the same level is posed and tested the same way (the head mesh reaches
  down over the neck's base and the tops of the shoulders, under every collar and yoke), counted apart; so are the body's
  vertices on the neck ring the head meets (they can neither move nor go). Shoes (region 27) are not counted: a sole stands
  ON a sandal's footbed. ~3 - 10 s a person.
- **Why skin came through** (the check on the master files, and its pictures): (a) skin left under clothes - the build cuts
  the skin under ITS outfit with a margin of its own and leaves patches (the shoulders under a shirt, the armpits); the made
  outfits' `"under"` key cut only where the cloth lay within 3 cm, so wherever a seam or a fold let the cover test slip,
  an island of skin stayed, and a 2 - 3 cm ring round it (Walter's rolled shirt: both shoulder tops - the owner's "a hand's
  width when he shrugs"); (b) weights - the build's garments carry weights of their own, sew.py's made garments the field
  of round 3 with the twist folded into the main bones, the skin its own twists and correctives: when an arm rises and turns,
  skin and the cloth over it part by centimetres at the shoulder, the armpit, the elbow; (c) the levels - a garment's level
  is decimated to its cap apart from the body's, and the coarse body's flat triangles stand out through a finer garment's
  curve (the soldiers' level 2: 140 - 150 vertices through the uniform - Cole's specks); (d) the HEAD: the head mesh's
  lower rim (neck, trapezius, the shoulders' tops next to the neck) lies under the collar and the shoulder seam, weighted to
  neck and clavicles, while the made shirts carried sew.py's weights there - the file's rest frame is already a turn of the
  clavicles, so even at rest Walter's head skin stood up to 1.2 cm out of his rolled shirt's shoulders: THE hand's width the
  owner saw (in the first game run of this round both shoulders showed it; the body skin was already cut there).
- **THE FIX** (`make_mh_people.py` "SKIN UNDER CLOTHES"; per level, against the garments AS WRITTEN - every Decimate of a
  level is put on before anything is measured):
  - CUT: a body vertex is UNDER a garment when the garment is on its normal's line from 2 cm inside to 5 cm outside, or - where
    that ray slips through a seam or past a fold - the garment's nearest point within 2.5 cm has the skin on its inner side;
    ISLANDS of skin not under a garment smaller than 10 cm across and away from the neck ring count as under it. A vertex
    under a garment is cut when it is 2 cm or more along the skin from any that is not (`FIT_MARGIN`: an opening - a cuff, a
    hem, a neckline - shows skin into it, never the void) and away from the neck ring the head meets; a triangle goes when
    its three vertices are cut. This replaces the `"under": {"mi_body": ...}` key for the skin (that key still works for
    garments under garments).
  - PUSH: the skin under a garment that is still drawn (the margin, and the cut triangles' edge) lies at least 4 / 6 / 9 mm
    (levels 0 / 1 / 2) under it: moved in along its normal, at most 2 cm, 0.8 of that at the very edge of the covered
    skin and all of it 1.2 cm in, evened out; not within 4 mm of the neck ring, in full from 2 cm.
  - RIDE: that same skin takes the weights of the garment over it (the mean of its 8 nearest vertices, as written), 0.8 at
    the edge, all of it 1.2 cm in - it moves as the cloth does.
  - FIELD: a build garment's vertices take the skin weights of the skin under them - the WHOLE body of the same level and the
    head's skin of the same level (made garments round 3's field: the 24 nearest vertices, each by how little farther it is
    than the nearest; with the twists - the same rows the skin uses). The whole body comes from `body.dna`
    (`garments/mh_body.py`) for everyone now, as a weight source; the build's own (cut) body is still the one drawn for a
    build outfit. Made garments keep sew.py's weights (collar and armpit rules) except toward the head: within 3 cm of the
    head's skin the field in full, none from 7 cm (`HEAD_FIELD`); their body skin RIDES.
  - HEAD GUARD (in the file's own rest frame, after the body file's vertices are made; the head of that level is written
    first): a garment vertex less than 4 mm outside the head's skin is set out to it; a head-skin vertex outside the garment
    lifts the garment's vertices within 2.5 cm round it by as much and 4 mm more, falling off. The head files are not
    touched (they are the face's, and one head serves every outfit).
- **THE CLIP RULE** (as the paint rule): the cook writes the body files into `<out>/_clip_stage/<file>/`, checks them, and only
  then moves them into `<out>`; more than `clip_check.limit(skin) = LIMIT_MIN + LIMIT_SHARE x skin vertices` through at any
  level stops it (exit 5) with the files and its log left in the stage folder. `VIBE_CLIP_LIMIT=<min>,<share>` to try other
  numbers; `--no-clip-check` no check; `--no-clip-fix` the cook as before (to compare). `VIBE_FIT_DEBUG=<x>,<y>,<z>` (file
  metres) logs the cut / push state of the body vertices within 2 cm of that point.
- **Recook**: `tools/character/recook_bodies.sh <out dir> [<who> ...]` - every identity's first outfit with
  `make_mh_people.py --body-only` (new: only the body files and their `.sway`; heads, hair, face shapes, rigs, atlases,
  `cast.txt` untouched) and every further outfit of `mh_<who>.outfits` with the game file it was last cooked with (the newest
  `<raw root>/_made*/<outfit>/<who>.json`); RAW / TILES / BLENDER from the environment. ~20 - 60 s a cook.
- **Walter's rolled shirt** (`wardrobe.json` `shirt_rolled`) is worn now: weight 1 (was 0 for the shoulders).
- **Measured** (`clip_check.py` over the whole cast, 41 identities + 27 further outfits = 68 bodies x 3 levels; body skin +
  head skin through, in any of the 73 poses; the neck ring apart): master 6 044 / 3 104 / 3 636 (levels 0 / 1 / 2; of it
  head skin 1 733 / 932 / 698) -> recooked 1 151 / 707 / 869 (head 494 / 431 / 522): -81 / -77 / -76 %. The worst before:
  Walter's rolled shirt 299 / 109 / 68 -> 35 / 29 / 36, police shirts 230 - 291 -> 9 - 55, the soldiers' uniforms 111 - 206
  -> 9 - 36, Dominic's jacket 207 -> 4, Nadia's bar outfits ~200 -> 4 - 7. What is left: 0 - 3 vertices a person in the
  everyday poses (walking, sitting, the counter, talking); most of the rest is with both arms over the head (the clap, the
  jumping jacks, stretching: skin at an armhole's edge, the margin) and the collar line at level 2. A few people who had
  little got slightly more (Asha 11 -> 16, Nina 13 -> 30, Sofia 5 -> 14 at level 0 - kit garments near the neck now take the
  skin's weights, not their own). Body skin vertices drawn over the cast: 382 k / 178 k / 57 k -> 336 k / 151 k / 47 k (more is cut under cloth;
  the made outfits keep a little more, the margin). Per person: run `clip_check.py` on both folders.
- **The gate's numbers**: `LIMIT_MIN, LIMIT_SHARE = 40, 0.02` - every recooked file passes; 46 of the master's 204 would not.
- **In the game** (two runs, `VIBE_MH_ID=13 VIBE_MH_OUTFIT=1 VIBE_NPC_CAM=group VIBE_FACE_CAM=1.5 VIBE_FACE_CAM_TURN=45,300,1200
  VIBE_SHOT_SEQ=300,7`, every person of the group as Walter in the rolled shirt): `build/trshot/clip_game_before_s*.png` - the
  body fix alone: skin-coloured patches on both shoulders' tops (the head mesh) -, `clip_game_after_s*.png` - none.
  Offline sheets: `clip_walter_rolled_before_lod0.png` / `clip_walter_rolled_after_lod0.png` (jumping jacks, skin through in red).
- **Files that change** on a recook: every body file (204 `.qchar`), the `.sway` of 14 bodies (the field weights move their
  chains' weights), two new (`isaiah`, `trey`: long T-shirt hems - they were never cooked under the sway rules), one gone
  (`jelena`: her top is tucked in by game.json - the sway rules make it rigid; her last file was older than that key),
  `mh_walter.outfits` (shirt_rolled 1). Heads, hair, `.qfm`, rigs, atlases, `cast.txt`: unchanged.
- **Open**: skin inside closed shoes is not counted; build_fit's corrections and the live sway are not in the poses; the head's
  skin is only cleared by moving the cloth (the head files are untouched: one head for every outfit); the neck ring (21 / 102 /
  229 vertices through over the cast, levels 0 / 1 / 2) cannot move; skin under cloth that stands more than 5 cm off it is kept (a loose sleeve, a skirt: by design,
  so no opening shows the void); only one game check (Walter, the rolled shirt, `VIBE_NPC_CAM=group`).

## People's kit leftovers: a police cap, pilots, women workers, the service pistol, the hero's wrist (2026-12-10, agent "kit")
Five small leftovers of the cast, police and grip rounds (the index finger of the fifth is not solved). Cooked files: 3 new kinds, no atlas change, no protocol change.
- **HATS AND THE HAIR UNDER THEM, FOR ANY OUTFIT** (`tools/character/mh_kit.py hat_hair`, `make_mh_people.py`). Until now only an
  identity's FIRST cook cut hair (the soldiers' helmets): an outfit cook wrote body files only, so a hard hat sat in the
  hair and no woman could be a worker. Now an outfit with a hat (game.json `"hardhat"` or `"cap"`) writes hair files of its
  own, `mh_<who>_hair_<outfit>_lod{0,1,2}.qchar`: the identity's hair file with the SAME vertices in the same order (the
  beard's `.qfb` bindings, the spring bones' rows and the uv all hold) and fewer triangles - a triangle goes when one of
  its corners is under the hat (on a line from the hat's middle that meets the hat: inside it, or standing out through
  it). All of it under the hat: no file. The outfit's line in `mh_<who>.outfits` says `hat 1` (`mhp::Outfit::hat`); the
  engine then draws `PeopleState::mh_hat_hair[id][outfit - 1]` instead of the identity's hair (`player_body.cpp`), nothing
  where there is no file; `face_morph_gp_w` takes it as the identity's hair (a beard still follows the jaw under a cap).
  Recooked with it: the men's worker outfits (orlando, victor) and the three police outfits.
- **THE POLICE CAP** (`mh_kit.py cap`, game.json `"cap": true`, `wardrobe.json` `police`): a peaked cap made in the cook on
  each head - band 4 cm with two rows of 2 cm checks, a crown wider than the band and higher at the front, a drooping
  peak, a badge of our own (an eight-pointed star with a round boss; no real insignia) - rigid on the head joint, appended
  to the outfit's body file as the vest is: 424 / 216 / 88 triangles. No new texture: navy is the THIRD colour (palette
  `police_cap`), silver checks and star are the kit tile's steel patch as it is (`own`), the peak the tile's dark ground.
- **PILOTS** (`npc.h is_pilot`, `npc_impl.h dressed`, `mhp::kPilot`, `wardrobe.json` `pilot`): the airfield's pilots (role
  Pilot) are Dress::Garrison with bit 7 of the look set and bit 3 clear - nobody else of the garrison keeps bit 7 (their
  look bytes change: half of the garrison's people are another face of the cast than before) - and wear the outfit `for
  pilot` when the cast has one (`pick_uniform`; none: the garrison off duty, as before): the made fitted shirt in white
  (`pilot_shirt`) over the wearer's own trousers, dark (`pilot_trousers`), and SHOULDER BOARDS (`mh_kit.py epaulettes`,
  game.json `"epaulettes"`): a dark board on each shoulder lying on the shirt as written (rays from above), three gold
  bars (THIRD colour, `pilot_gold`), each vertex with the weights of the cloth under it. jurgen, victor, grace.
  `VIBE_MH_JOB=1` now turns through four uniforms.
- **WOMEN WORKERS** (`wardrobe.json` `worker_f`; etta, sanne): the women's own tops are camisoles and crop tops, so their
  worker outfit is the made fitted shirt in high-vis orange over their own trousers in navy, the shader's bands, the hard
  hat, the hair under it left out. `pick_uniform` gives a woman worker one of them (it fell back to the men).
- **THE SERVICE PISTOL** (`tools/weapons/make_pistol.py` -> `assets/pistol.glb` 3 860 triangles, `assets/pistol_lod1.glb`
  1 147; an invented striker-fired pistol, no make, no markings; plain colours as the other guns). `props.cpp load_gun`
  takes the drawn length (0.217 m; rifles 0.85) and places it so that the middle of its grip lies on `WeaponDef::grip_r`.
  WHO HOLDS IT (`npc_world.cpp`, `MpAvatar::pistol`): a police officer on foot who is armed (`npc::armed::armed_now`,
  unchanged) - with Item::Pistol in his hands or his hands free; Item::Rifle and every soldier: the rifle. Only what is
  drawn and held changes; who is armed and who fires is as it was. THE TWO-HAND HOLD is the rifle's chain with a pistol's
  measures (`tps.cpp held_pistol_def`): the "butt" is the slide's rear, held out before the chest's middle; low ready with
  the muzzle 45 degrees down before the belly (running too); aimed, the rear sight on the eye's line to the target 44 cm
  out; the support hand wraps the firing hand - `fore_r` 0, so `grip_l` is the palm's own place on the grip's left side,
  the fingers by `pose_l` round the front, no in-line elbow; `WeaponDef::stock` 0 (new; 1 for a long gun): no collarbone
  turned to a butt, no head canted to a stock. `npc_muzzle` gives the pistol's bore end. From the middle level of detail
  on the coarse model. `VIBE_TEST_NPC_PISTOL=1`: every armed person holds it (pictures).
- **THE HERO'S WRIST IN HIS OWN VIEW** (`make_mh_people.py --fp-cuff=<m>`, `PeopleState::mh_body_fp`): the sweater's sleeve
  ended ON the wrist joint (measured on the file: sleeve to 0.0 cm, skin to 1.5 cm up the forearm). One more body file,
  `mh_hero_body_fp_lod0.qchar`: the first outfit with the last 9 cm of each sleeve pressed together along the forearm so
  the cuff ends 2.5 cm short of the wrist; the skin rules run against the sleeve as moved, and the build's own body has the
  skin (to 4 cm up the forearm now: 1.5 cm under the cuff). Drawn for the player's own eyes only (`player_body.cpp`;
  `VIBE_NO_FP_BODY=1`: the body everybody sees); grip4's thinning of the forearm rows stays.
  `blender -b --python tools/character/make_mh_people.py -- <raw>/c_hero hero <out> --tiles=<tiles> --fp-cuff=0.025 --no-face --no-pack`.
- **THE THIGH GAP** (2026-12-14, agent "legs"; `tools/character/leg_fit.py`, called by `make_mh_people.py write_qchar` for
  every body file; `--leg-fit=<k>` / game.json `"leg_fit"`, 0 = off): from behind, the run read as legs together - the
  trouser legs touched from the crotch to the knee. The hero's hip joints (18.7 cm apart) are a normal man's, so the
  skeleton is NOT changed; instead the inner half of each thigh is drawn k = 0.2 of its way toward the hip-knee line,
  laterally only, from 2 cm below the garment's crotch (full 6 cm further down) fading out over the 12 cm above the knee
  joint, times the vertex's weight on that leg. Skin and garments move by one field, so the clip rule's counts are
  unchanged. The nearest level's crotch height is used for all three levels (a far level's coarse triangles cross the
  middle lower down). Measured (lod0, legs straight under the hips): gap 8 cm below the crotch 0.4 -> 3.7 cm, mid-thigh
  2.5 -> 5.5, above the knee 3.6 -> 4.8; a stride 1.7 -> 4.9 / 3.7 -> 6.1; the rest pose's top of the thighs still
  touches (0.7 -> 0.9 cm). Recooked: the hero only (`TILES=<copy> bash tools/character/recook_bodies.sh <out> hero`, then
  the `--fp-cuff` line above); the rest of the cast gets it at its next body cook. Numbers and pictures:
  docs/animation/lafan.md "Motion, round 8".
- **OPEN: the hero's support index still lies flat.** Measured in the game (`VIBE_LOG_GRIP`, which now logs each knuckle's
  distance too): 30 / 28 / 14 degrees from the animator, 7 / 6 / 3 as drawn, the tip 2.6 cm off the fore-end. The knuckle
  is NOT at the surface (2.4 cm off it): the finger's first bone comes down onto the fore-end, its MIDDLE joint is the part
  in the gun, and `wrap_fingers` opening the finger as one movement lays it flat. Two rules were tried in the game and
  taken out again: counting depth from the knuckle (no change), and letting the middle and last joint curl on after the
  opening (6 -> 9 and 3 -> 5 degrees: the last joint meets the fore-end at once). What it needs is the hand's place on this
  body (the palm 0.3 cm off, the knuckle row too close over the fore-end), not another finger rule.
- **A look without the game**: `tools/character/qchar_sheet.py -- <cooked dir> <who>[@<outfit>] <out.png> [--tiles=<dir>]` -
  body, head and (hat) hair of the cooked files in flat part colours, six views (hats, boards, hair cut under a hat).

## Brows that are brows; the player's body speaks; the soldier's jaw (2026-12-10, agent "brows")
The owner, on the bartender in the new talk's close-up: brows far too heavy and dark - thick black painted bars.
- **What it was** (`build/trshot/brows_nadia_before_closeup.png`, `brows_cast_sheet_before.png`): two things, and for the whole
  cast, not her alone. (1) THE CARDS: `people.glsl` drew a MetaHuman's brow cards at 0.6 of the hair's colour - but hair
  itself is seen well above its colour (the strand lobes of `people_light.glsl`), so mid-brown hair came with near-black
  brows, dithered to black dots. (2) THE SHADE under them (`make_mh_people.py` "THE BROWS"): 2.5 mm round EVERY point of
  every card, tips included - a brow's hairs lie over each other and their tips fan out past its body, so the shade was a
  filled bar half again as high as the brow with the cards' ragged outline.
- **The cards' colour and cover** (`people.glsl people_mh_surface`, part 5): dark hair's colour x 1.9, going to x 0.85 for
  fair hair (linear red 0.3 up) - a little darker than the hair as seen, and its hue (red: brown 0.076 -> 0.14, was 0.046;
  black 0.012 -> 0.023; blond 0.35 -> 0.30); and three quarters of the cards' coverage - single hairs over the shade, not a
  dotted bar. Lashes as before. (First try, colour^0.8 x 0.75 at full cover: still near black in the bar's shade -
  `brows_nadia_after_closeup_run1.png`.)
- **The shade is a GROOMED shape** (`brow_lines`, `brow_groomed`; game.json `"brow_groom"`, default 0.75, 0 = the old shade):
  along the brow, in 24 steps from the nose out, the lower and upper line that hold the middle 75 % of the cards' points in
  height - both brows' cards together, mirrored, so the two brows are one shape -, evened along the brow, a soft edge of
  1.2 mm; never beyond the old shade (a gap in a groom stays a gap). `"brow_taper"` [from, to] (default [0.55, 0.6]): the
  shade thins toward the tail. New defaults for everybody: tone 0.8 of the hair's colour (was 0.6), edge blurred 1 texel,
  outline noise 0.4 (was 0.9), colour grain 0.5 (was 1). Tried and dropped: only the root half of each card (a brow card's
  uv does not say which end is the root - the two brows came out different); the old shape smoothed and cut at a level
  (where the two brows' cards differ the cut makes them differ more).
- **Her own** (`mh_project/cast.json` nadia, `mh_raw/_game_brows/nadia.json`): `brow_groom` 0.6, `brow_paint` 0.45,
  `brow_tone` 1.1 (a LIGHT shade in her hair's brown), `brow_blur` 1.5, `brow_edge` 0.25, `brow_grain` 0.3, `brow_taper`
  [0.5, 0.45], and **thinner cards**: `"brow_cards"` [0.65, 0.5] (`brow_cards_thin`) - every level's brow cards drawn toward
  the brow's middle line, their height over it x 0.65, x 0.5 at the tail (a vertex moves 4.3 mm at most); done after the
  shade is painted. Her head files and face shapes are cooked again for it.
- **Lashes and liner**: looked at in the same close-ups - see the pictures; not changed.
- **Recook**: the 34 identities with a skin tile cooked again for their tile only (`--no-pack --no-face` into a scratch
  folder; outside the brows' box no texel of colour or normal tile changed - checked on three), then Nadia fully and the
  pack. Against the master: the two skin atlases, Nadia's head levels and `.qfm`.

**The player's body speaks** (`anim/speak_body.h`, tests `[speakbody]`; `player_body.cpp` "HE SPEAKS"; the animator's new
inputs `head_nod` / `head_tilt`, applied at the end of `look_layer`). From the talk's `talk_player_speaking(&energy)`:
- a NOD with each stressed syllable (6 degrees at full stress, down over 0.07 s, back over 0.24 s; neck 30 %, head 70 %; the
  stress handed in x 2.5 - the slow low voice's stressed syllables measure 0.2 - 0.35, and at x 1 the nods were under 2
  degrees: not seen);
  an unvoiced line nods slowly by itself every 1.7 s;
- a slight TILT of the head for the line (2.4 - 4.3 degrees, the side the line's own, eased over 0.55 s);
- ONE MOVE a line, 0.35 s in (`talk_calm.h kLineGestureAt`): the talking hand - `Gesture::Talk` at 1.2 of the calm talk's
  size (0.54 of the way up: in front of the stomach, under chest height; at 0.36 it stayed under the counter's edge in the
  talk's shot), its pace and its 1.5 s in and out - when the last
  hand began 6 s ago (`kMinGap`), else a shift of the weight (`Gesture::Shift`) when the last of those is 3 s ago;
- his eyes stay on the listener (the look of round 3; the darts and blinks are the talk's own face layer).
Every body: the soldier and the MetaHumans are posed by the same animator. `VIBE_NO_SPEAK_BODY=1`: none of it;
`VIBE_LOG_SPEAK_BODY=1`; `VIBE_TEST_SPEAK_SHOTS=<tag>` (a picture every 9 frames while he speaks).

**The soldier in kit moves his jaw** (player_mh 0; `player_body.cpp`, same block): he has no face shapes, but the canonical
skeleton has a jaw joint and the animator already turns it (`in.face_jaw`, 0.06 s spring - how MakeHuman talkers spoke).
While he speaks: 0.03 + 0.30 x min(2.5 x energy, 1) radians. The energy is the STRESS of his line (0 under a jaw opening of 0.14), so
soft syllables leave the mouth nearly shut: an opening and shutting on the stressed syllables, not lip sync. Better with
no new asset: the talk handing out the curve's own jaw opening (`w[JawOpen]` before the stress curve) as a second number.
Real lips would need the hero's shaped head under the helmet (the kit on the MetaHuman body, as the soldiers of the cast).

**Seen in the game** (two runs, the talk at the beach bar, every line of hers in the close-up, the shaders ready;
`build/trshot/brows_*.png`): her brows before (`brows_nadia_before_closeup.png`), after the first shader try in the
afternoon's shade (`brows_nadia_after_closeup_run1.png`), final in the morning (`brows_nadia_after_closeup_morning.png`):
thin, arched, tapering, brown, single hairs - still dithered dots close up, as every card is. The cast's shade as
texture crops: `brows_cast_sheet_before.png` / `_after.png`. The player speaking: the MetaHuman man with the first
numbers (`brows_player_speaking_strip_run1.png`: nods under 2 degrees, the hand under the counter's edge - hence the
gain and the larger hand), the soldier with the final ones (`brows_soldier_speaking_strip.png`; logged: nods up to 5.9
degrees, tilt up to 3.4, jaw up to 0.17 rad, a talking hand on four lines and a weight shift on the fifth).
**Not seen**: the final nods / tilt / hand on the MetaHuman bodies and the woman (player_mh 2: same code, no run left);
the cast's new brows in the game on anybody but Nadia (texture sheet only); fair-haired brows with the new card colour.

## The dress rules: who is seen where in what; the cast's self-check (2026-12-10, agent "castfix")
A review tour (pictures `build/trshot/tour_*`) found people who did not fit their place: a woman on a sunbed in long sleeves and
trainers, shoppers and an airbase technician in vests and shorts, the bar's evening guests bare-chested, clerks in anybody's
clothes, nobody at the hospital, a pad technician in a T-shirt - and people near black in full sun.
- **Why the clothes were wrong.** An identity's `places` (its rig) say where its FACE belongs; what it wears there was its first
  outfit, whatever that is (sanne: long sleeves, yoga trousers, trainers - "beach"; tessa: a vest, shorts, flip-flops - "civil";
  mateo: bare-chested in shorts - worn at the bar at night, his shirt only by the weights). A place with nobody of the sex fell
  back to a civilian (a woman technician: tessa at the airbase's gate). Scenes (`at day|bar`) only added outfits, they kept
  nothing out.
- **THE DRESS RULES** (`engine/mh_people.h` `Ctx`, `Wear`, `parse_wear`, `pick_wear`, `wear_allows`; `player_body.cpp people_look`
  "THE DRESS RULES"; the table **`assets/people_mh/wear.txt`**, written by hand - not the cook's, the cook never touches it).
  A CONTEXT is where somebody is seen: `beach` (the beach's guests by day), `bar` (its evening guests and the DJ - bit 3 of the
  look byte), `street` (Dress::Civilian: the service station, the shopping centre, Shoreside, visitors), `office`, `tech`
  (Dress::Technician: the pad's and the airfield's crews), `shop` (the shops' staff). A row lists an (identity, outfit) pair seen
  there: `wear <context> <who> <outfit|own> [<weight>] [top r g b] [bottom r g b] [third r g b] [bands worker|medic]`. A context
  with rows is ruled by them ALONE: the person is one row, by a hash of the person and the weights, of his sex - of the other
  when the context has none of it. A
  row's colours replace the outfit's own lists (the staff shirt's teal, a technician's overall blue), `bands` lays the reflective
  tape (and makes the third colour the hard hat's). A context without rows is as before (places, weights, scenes). Soldiers,
  the garrison off duty, the beach's staff, paramedics, quarry workers and the police are the jobs', not the table's. No file
  is cooked for it: the staff outfit is the made fitted shirt (`shirt`, `shirt_rolled`) recoloured, the technicians' work
  clothes the worker's outfit (`worker`, the women's `worker_f`) in blue or grey. The pick is a look (the same on every machine with the same folder): NO
  protocol change.
- **The shops' staff** (`npc/npc.h is_shop_staff`, `npc_impl.h dressed`): a Clerk is Dress::Office with bits 7 and 3 of the look
  both set, as the police are on Dress::Garrison; no other office person has both (dressed() clears bit 3). The byte goes over
  the wire as before.
- **The hospital's staff** (`levels/city/places/hospital/people.nav`, written by hand; `npc_world.cpp` adds it as the LAST site, so everybody
  else keeps his number): the hospital had no people of its own - paramedics only with an ambulance on a call. Six "group" spots
  in two groups on the walkway under the emergency entrance's canopy (the kerb between the wall and the bollards, clear of the
  ambulances' ways), `dress medic` (npc.cpp: a site's people all in Dress::Medic, as `dress worker`) - drawn in the paramedics'
  uniform of the cast. `set_make_room` (the traffic making room for paramedics at work) now takes only the ambulances' own
  paramedics (the views from `npc::kMaxViews` on), not everybody in that dress. A shot person's successor keeps the site's dress
  (a quarry worker's came back in plain clothes).
- **THE DARKEST SKIN** (`shaders/people.glsl people_mh_surface`). Three skin tiles (zuri, mikel, kaia: the darkest preset) have a
  base colour of 0.04 / 0.013 / 0.008 linear (measured from the atlas: tile means 0.22 / 0.12 / 0.08 sRGB against 0.31 - 0.70
  for every other) - made for a skin shader whose scattering and sheen give most of what the eye sees of very dark skin. Lit as
  a surface she was a silhouette in the sun ("near black and bald": her hair, black twists close to the head, could not be told
  from her skin) and nothing in the shade. The skin's colour is lifted where it is darker than skin is: x 2.2 at luminance 0.02
  and under, nothing from 0.12 up, the hue kept. NOT a missing or mis-indexed tile: `cast.txt`'s third column, the atlas' rows
  (8192 x 9216 = 36 tiles, 35 used) and the wardrobe's v scale were checked - all right.
- **THE SELF-CHECK** (`player_body.cpp` init_people "THE CAST'S AUDIT", `people_check`; log tag `[castcheck]`). At start-up, once:
  an identity whose body / head / rig is missing, a missing level of a body, a head, hair or an outfit, an outfit without files,
  a skin tile past the atlas' tiles (the PNG's header), every line of wear.txt that names nobody of the cast or an outfit he has
  not got; then one line with the count and the rows per context. In a test run (`VIBE_TEST_VIEWS`, `VIBE_NPC_CAM`,
  `VIBE_NPC_CAM_AT`, `VIBE_TEST_HOLD`) or with `VIBE_LOG_CAST=1`, every person DRAWN is looked at once: a line for the old
  MakeHuman body although the MetaHumans are on, a MetaHuman's look on another build's body (the outfit's files missing: a
  MakeHuman body with a skin tile's number as its skin tone - black), an (identity, outfit) pair the rules do not list for where
  he is seen; and a running count. `VIBE_LOG_CAST=2`: a line for everybody (who wears what where); `=0` off. One set lookup a
  person a frame while on.
- **The player's stubble** (`tools/character/make_mh_people.py`, game.json `"stubble": <0..1>`, default 0.55 as before): the hero's
  face in the bar talk's close-up was dark and blotchy round the jaw - his "short stubble" groom was painted as 55 % of the skin
  in the hair's colour with the full speckle, a beard's shadow from the sideburns to the neck (his tile was a copy of orlando's
  but for the hair). 0.26 for him (under 0.4 the speckle is evened too). Only his skin tile changes (`skin_hero_c/n.npy`) and
  with it the two skin atlases.
- **Tests**: `[mhpeople]` the table's parse, pick and faults; the repo's `wear.txt` against `cast.txt` and every `.outfits`
  (no row names nobody, a bikini only on the beach, a dress only at the bar, both sexes in every context);
  `[npc][police]` a clerk is shop staff and nobody else is.
- **DRESSED FOR THE WAY HOME** (2026-12-11, agent "dress"; `engine/beach_dress.h`, `mh_people.h pick_home_wear`,
  `npc_world.cpp npc_pose` "DRESSED FOR THE WAY HOME", `state/people.h kDressStreet`). The owner: a beach day guest walked home
  on the boardwalk after nine at night still in her bikini. CAUSE: a day guest's context was `beach` (look byte bits 7 and 3
  clear) for as long as the agent lived - on the sand, on the stairway, on Shoreside's street, in her car, at night - so she
  was one of the `beach` rows everywhere. NOW: a day guest off the sand (outside `beach::kSandBox` by 2 m; back on 3 m inside)
  or anywhere after dusk (20:00 - 06:00, the NPC world's clock) is drawn from the `street` rows: her OWN street row(s) by the
  weights; none: her own `bar` row (a summer dress, a shirt); none (tessa, celeste, asha, isaiah, trey, kelvin - one outfit,
  beachwear): somebody of the street of her sex - another face. The MakeHuman fallback: the civilians' outfits. THE CHANGE IS
  NEVER SEEN: made only while the person is off screen (her middle outside the view with a metre's margin), hidden in a car,
  or beyond 40 m; the wish must hold 1.5 s and a change waits 30 s after the last (and after she is first seen) - no back
  and forth. A person newly under a view's number is dressed for where he is at once. Each machine decides for itself from
  the view's place and the clock: `a.dress | kDressStreet` (0x40) into `people_look` - NO protocol change; two machines may
  change her at different moments (each out of its own sight). Not done: a change at a moment of cover in plain sight (the
  stairway's top) - a guest watched within 40 m all the way home keeps her beachwear until she is out of sight; the bar's
  evening guests are unchanged (already dressed). Hooks: `VIBE_NO_HOME_DRESS=1` (as before), `VIBE_LOG_DRESS=1` (a line per
  change), `VIBE_NPC_CAM=homeward,...` (the eye with a day guest walking home in street clothes). Tests: `[beach][dress]` (the rule, the two lines, the hold, no flicker), `[mhpeople][dress]` (the pick; every beach
  row of the repo's `wear.txt` goes home out of the beach's rows, same sex, never in an `at day` outfit).
- **Not this work's** (the people's lighting, `people_light.glsl` / `deferred_lighting.frag`): hair two-toned by the sun - the
  strand lobes and the scattering term (`people_hair_multi`: colour^0.75 x 0.35, `people_hair_sun`) are added only on the sun's
  side of the head, the shaded side has the plain colour in the place's light: mid-brown hair (0.075 / 0.032 / 0.007) reads
  straw-blond from the sun's side and dark brown from the other; people in shade under canopies dark (the same skin colours
  that are right in the sun).
- **Open**: the technicians' and the staff's outfits are recolours, not garments of their own (no polo, no coverall, no name
  badge); four staff faces, five technicians; the hospital's staff stand outside only; the bob
  hair's inner cards show under the chin from below (a card set made for strands).

## Thirteen new faces, other hair, more people in the medic's uniform (2026-12-10, agent "cast3")
The owner: "make more variations of people. Different hairs. Different faces." The cast was 41 identities; the beach, the bar,
the service station, the shopping centre and Shoreside showed the same faces over and over, and the hospital's six paramedics
were all one man (jurgen: the only man with a medic outfit - `pick_uniform` picks among those who have one).
- **THE NEW PEOPLE** (UE: `mh_project/cast.json` - each a mix of two presets' faces, skin of its own; `scripts/army_batch.sh
  <who>`; raw `mh_raw/c_<who>`; table in `mh_project/cast.md`). Identities 41 - 53, 11 of 13 caucasian presets:
  henrik 41 (m, about 56; Walter + Bruce; a balding cut painted round the sides, a full beard, grey), lukas 42 (m, about 30;
  Lorenzo + Dominic; slicked back, near black, stubble), finn 43 (m, about 21; Orlando + Lorenzo; short curly with a fade,
  light brown), magnus 44 (m, about 36; Bruce + Victor; a man bun, dark blond, full beard, 1.88 m), ruben 45 (m, about 47;
  Jorge + Orlando; short and clean, dark with grey, a pointed goatee), theo 46 (m, about 64; Walter + Victor; receding and
  messy, grey, a full moustache), dario 47 (m, about 31; Mateo + Omari; an afro fade, black, chin strap), freya 48 (f, about
  24; Jelena + Lani; a braided updo, blonde), ilse 49 (f, about 42; Grace + Vivian; a bob with a fringe, near black), marta 50
  (f, about 45; Etta + Jelena; short side-swept fringe, light brown), rosa 51 (f, about 33; Lani + Vivian; long wavy, auburn),
  ava 52 (f, about 26; Celeste + Aera; shoulder length layered, chestnut), yara 53 (f, about 36; Sunita + Ada; long straight,
  black). Heights 160 - 188 cm, builds slim to heavy (Fat -0.5 .. 1.3). The women a light make-up (thin liner, natural lips).
  Their UE outfits are the kit's in new combinations (tee + jeans + loafers, a sleeveless shirt over shorts and flip-flops,
  a sweater over trousers, a blouse with flats ...); the made garments add 21 outfits (`tools/character/garments/wardrobe.json`):
  `medic` for henrik, lukas, ruben, ilse, yara; `shirt` (plain, check, stripe) for lukas, finn, magnus, ruben, dario, ilse, marta;
  `shirt_rolled` for henrik, theo; `bikini` + `sundress` for freya and rosa; `sundress` for ava. Long hair and the sundress sway
  (the cook's spring chains: rosa 5 chains, marta 4, magnus' bun 2).
- **WHERE THEY ARE** (`assets/people_mh/wear.txt`, 45 rows more): the beach by day (freya, rosa in bikinis; finn, magnus, dario),
  the bar at night (freya, rosa, ava in sundresses; finn, magnus, dario, lukas in shirts; henrik, ruben, ilse, ava), the street -
  the service station, the shopping centre, Shoreside - (henrik, lukas, finn, ruben, theo, dario, ilse, marta, ava, yara), the
  offices (ilse, yara, ruben, lukas), the shops' tills (ilse, marta, lukas, ruben in the teal staff shirt). Paramedics: 4 men
  (jurgen, henrik, lukas, ruben) and 4 women (vivian, etta, ilse, yara) - the hospital's groups and the ambulances' crews vary.
- **kMaxIds 48 -> 64** (`engine/mh_people.h`; `people_caps.h kMhGirths` with it; builds 7 .. 70). What scales with it is per
  identity on the CPU (state/people.h's mesh tables, the face-shape heads `FaceMorphState::kHeads`, sway defs) - no GPU table of a
  fixed size. NOT replicated: an NPC's identity is a pick on each machine from its look byte and the cast; no protocol change.
  The facial hair's bindings (`kBindUints`, 1 MB) are 48 % used with the new beards.
- **The skin atlas grows downward** as the wardrobe did: 4 tiles a row of 2048 x 1024, 35 -> 48 tiles, 8192 x 9216 -> 8192 x 12288
  (`people.glsl` takes its size from the texture: nothing to change). The wardrobe atlas 8192 x 9216 -> 8192 x 11264 (85.2 of
  100.7 M texels; new hair, brow and beard tiles, garments). GPU (BC7 with mips): about +67 MB skin (colour + normal) and +28 MB
  wardrobe; meshes +64 MB of files (body / head / hair levels and 21 outfits), face shapes +16 MB.
- **Cook fixes** (`tools/character/make_mh_people.py`): (1) A BALDING CUT - `Hair_S_BaldingStubble` has no cards (strands only)
  and was drawn as nothing; now painted as stubble round the sides and the back (`balding_fn`: the scalp zone under the crown,
  the forehead's corners receded), a zone of THE PAINT RULE. (2) FACIAL HAIR WITHOUT SCALP CARDS - a beard under a painted cut
  was left out with the hair file; the hair file is now the facial hair alone (its far level the beard's coarsest cards). (3)
  `mh_face_shapes.cook(..., tiles=)`: the beard's bindings (.qfb) looked for its tile in the master `_tiles` even in a cook with
  `--tiles=` - a trial cook's new beard got no .qfb. (4) A made garment on a slim body: the DNA's body level 2 lay 1.4 cm off the
  FBX's at the 98th percentile (finn) - the near level keeps 1 cm, levels 2 and 3 allow 2 cm.
- **Not used**: a high pony tail (no such groom in the creator; the cook's `tail` key lengthens a low one); `shirt_long` on ruben
  (THE CLIP RULE stopped it: 81 + 55 skin vertices through it in a yawn - he has the short-sleeved shirt); the first marta
  (`M_BobMessy`: its cards leave the crown bare - made again with `S_SideSweptFringe`; her face mix came out younger than meant,
  so her hair is light brown, not grey).
- **Seen in the game** (two runs, 11:00 and 21:00, `build/trshot/cast3_r1_*.png`, `cast3_r2_*.png`; sheets `cast3_sheet_game_faces.png`,
  `cast3_sheet_places.png`, the exports `cast3_sheet_raw_faces.png`): henrik (the painted horseshoe and the grey beard), lukas, ruben,
  theo, dario (the striped shirt in the diner), ilse (the teal staff shirt), ava, yara at the station and the shopping centre,
  marta at the station's bus stop, magnus and finn among the bar's guests going home; the hospital's two groups of paramedics in
  three or more faces and builds. The self-check: 0 faults, 48 skin tiles. NOT seen close: freya and rosa's faces by day (beach
  guests lie or sit - `VIBE_NPC_CAM mh<k>` takes nobody seated), finn by day, the bar's new faces lit (the run's night shots are
  dark). Seen and not this work's: a beach day guest in her bikini top on the boardwalk after 21:00 (day guests going home keep
  the day's outfit). Marta reads younger than meant and boyish from the front (the Etta + Jelena mix and the short cut).
## The player's uniform; a held look (2026-12-11, agent "uniform"; protocol 54)
(2026-12-14, agent "outfit_floor") **The outfit is a setting:** `GameSettings::player_outfit` (`player_outfit = <name>` in
vibe_settings.cfg; empty = his first outfit). `player_outfit_set` writes it (the intro's hand-over: "uniform"), `load_settings` gives
it back to `player_outfit_name_` (resolved against his body when drawn, as before); the wire sends the resolved index as before
(PlayerState::outfit) - no protocol change, no menu to fight. The file's values are read and written by `engine/settings_io.h`
(shared with `tests/test_settings_io.cpp`, `[settings]`).

**The ground on floors the lookup does not know** (free play; story scenes have their own floor, `PoseJob::floor`): the
animator's and the planner's ground (`anim_ground_height`: terrain, paved pads, pavements, the collider boxes near him) has
gaps where a floor is not one box - on floor 33 the lookup a metre ahead gave the terrain at 66.2 m (logged in the apartment,
`VIBE_HOME=tower VIBE_TEST_MOVE=1 VIBE_LOG_HILLS=1`). Two rules: (1) under the capsule's SUPPORT (`capsule_support_y_`: the
height his capsule stands on, kept 0.3 s through a dropped grounded flag, gone when his feet sink 15 cm under it) the lookup is
not believed more than 0.5 m down (`engine/ground_support.h with_support`; `PoseJob::support`, the planner's `mw.ground`); (2)
MotionBricks' stairs probe stops at an EDGE - the ground changing by more than 0.45 m from one 10 cm sample to the next
(`mbricks_policy.h probe_ground`, kEdgeStep). NPCs: their bodies get the lookup only within 20 m of the player, as before (no
support of their own). Tests `[mbricks]`, `[airborne]` (tests/anim/test_floor_ground.cpp). `VIBE_LOG_HILLS` also logs the support
and the lookup under and ahead of him.

The story's Ritler (the player's own MetaHuman, identity `hero`) in an army field uniform with a name tape reading
VIBE (RITLER until 2026-12-25), as an ADDITIONAL outfit (his long sleeves and jeans stay his first), and his head turned to look out of the bus's
window.
- **The outfit** (`tools/character/garments/wardrobe.json` outfit `uniform`, worn by `hero` / `c_hero`): the made FIELD
  JACKET (`patterns/field_jacket.json` - the fitted shirt's draft with the `long` sleeve's cut, 2 cm more ease, a second
  chest pocket, pointed flaps with a button on both, and a NAME TAPE 11 x 2.6 cm over the right pocket, the wearer's right),
  print `field`: woodland camouflage of the soldiers' four colours (`prints.py` kind `camo`, blobs `camo_cm` across), the
  tape olive with the name embroidered in black capitals (`prints.py` overlay `text` - a stroke font of our own, `GLYPHS`;
  the name is the print's: another name is another print). The tape's panel has `"uv_scale": 5` (new in `sew.py layout`: a
  panel given k times the texels a cm) - its letters are 30 texels high in the tile, readable in a close shot. Under it his
  OWN jeans painted in the same camouflage (`"paint": {"jeans_slm": "camo"}`), his own boots, and a WEB BELT the game draws:
  `"belt": true` -> the cook writes `belt 1` on the `.outfits` line (`make_mh_people.py BELT`, `mhp::Outfit::belt`) ->
  `people_mh_player_look` sets look row 3 a = -4 -> `people.glsl people_mh_surface` lays olive webbing at 0.98 - 1.03 m on
  whatever is worn there (the jacket is an own-coloured garment, part 10) with a dull buckle at the front.
  **Laid on the REST position (2026-12-14, agent "belt")**: the owner saw the belt "loose, or not part of the model". It
  was never geometry: it was drawn at 0.98 - 1.03 m of the POSED model position, so it stayed at that height while the
  body moved under it - a stride slid it up and down the hips, a crouch put it on the chest, a seat (the bus) across the
  chest and arms. Now `cube_skin.vert` hands the vertex's rest position on in `vShellBase` (cube.frag reads that only for
  tree impostors) and `people.glsl` lays every height-drawn mark on it (`g_people_rest`, set by `cube_main_surfaces.glsl`):
  the web belt, the police duty belt and chest squares, the paramedic / worker bands (MetaHuman and MakeHuman). They are
  part of the cloth they are painted on, skinned with it (at the belt: Hips and the thighs, a little spine), at every LOD
  and in first person; the leg fit does not reach 1 m. No body file changed. Wounds keep the posed position.
  Cook (copies, as always): `RAW=.. MADE=$RAW/_made_uniform OUT=<copy of people_mh> TILES=<copy of _tiles> blender -b
  --python tools/character/garments/wardrobe.py -- sew|sheet|cook hero@uniform`. Drape 166 s, cook 48 s. The clip rule:
  27 skin vertices through at level 0 (limit 104), 1 / 4 at levels 1 / 2. New files: `mh_hero.outfits`,
  `mh_hero_body_uniform_lod{0,1,2}.qchar` (0.83 / 0.28 / 0.09 MB; 21.7 k / 6.4 k / 1.6 k triangles - his first outfit
  23.0 k / 6.8 k / 1.8 k); the wardrobe atlas gains two 1024 tiles (jacket, painted jeans: 87.3 of 100.7 M texels, size
  unchanged 8192 x 11264).
- **Choosing it - the API.** A player's outfit is a CHOICE, by the outfit's name: `VulkanEngine::player_outfit_set("uniform")`
  (`""` / `"own"` his first; false when the body he has now has no outfit of that name - the name is kept, so a change of
  body keeps the choice where the other body has one too), `player_outfit_now()` the index worn now (0 the first). It is
  resolved against his identity's `.outfits` (`mhp::find_outfit`: weight 0 = files missing = not there). Everything that
  draws a player's MetaHuman takes it: his own body in first and third person and on a seat (`people_mh_player_look(mh,
  outfit)`), the story's body (`MpAvatar::outfit`), the corpse (`ragdoll.cpp`), the sway's outfit (`sway_ctx`, the local
  player's key), the ray-traced copy (`body_rt.cpp`: the outfit's own copy). `VIBE_PLAYER_MH_OUTFIT=<k>` still forces one
  when nothing is chosen. NOT yet: a menu entry or a settings key (no string settings exist) - the game's own code calls
  `player_outfit_set`.
- **On the wire** (protocol 54): `PlayerState::outfit` (0..7) in `PackedState::body`'s bits 4..6 (the body's choice keeps
  bits 0..3; the packet stays 45 bytes); the others draw that outfit of his identity when their cast has it, else his first.
- **A story scene** (`game/story_seq.h`): `actor <name> player ... outfit uniform` - he wears it while the scene plays
  (`story_player_outfit`; `player_outfit_now` prefers it), and afterwards what he had chosen before.
- **THE HELD LOOK** (`CharacterAnimationInput::head_look_w / _yaw / _pitch`, `CharacterAnimator::hold_look`, life_layers.cpp,
  after the idle look; runs on a seat's clip too, where the idle look is off): the head turned to a way set by the caller,
  radians from the BODY's forward, the head's own turn from the layers below taken into account. Shared out as a person
  looks out of a side window - `anim/look_split.h` `look_split` (2026-12-12, agent "gaze"; tests `[look]`,
  `tests/anim/test_look_split.cpp`): up to 20 degrees as the first version had it (eyes 0.12, chest 0.12 of the rest on
  Spine1 / Spine2, the rest neck 0.40 / head 0.60); past that the EYES go first (0.45 of every further radian, to 17
  degrees), the trunk takes 0.35 of what is past 20 degrees (to 20 degrees, over Spine / Spine1 / Spine2, so the
  shoulders come round), and neck + head get the rest, never more than 40 degrees together. The parts always add up
  to the turn asked. At 60 degrees on the seat: eyes 17, trunk 13, neck + head 33 (the first version, measured: eyes 7, trunk 13,
  neck + head 43 - the owner: "the position is a bit weird. The shoulders and neck"). Up / down a tenth in the chest, then
  neck 0.35 / head 0.65, each joint's nod about the head's side-to-side axis AS TURNED SO FAR (the first version used
  the axis from before the turn for every joint: turned to a side, part of a nod came out as a tilt of the head). Past 20 degrees the neck's own lean to a side from the
  seat's clip (`sit_idle`: 11 degrees to the left under a level head) is taken out - it read as a neck leaning away from the look.
  RULE: a new way of turning a head by a set angle goes through `look_split` - never most of a wide turn on the neck.
  Limits 75 degrees to a side, 26 up, 34 down. The weight eases over ~0.5 s (a spring), the way at a head's pace
  (`look_speed_max`, `look_accel_max`), so a new way given in one frame still turns as a head does.
  In a scene: `actor .. gaze <yaw deg> <pitch deg>` (held from the start; + yaw his right, + pitch up) and
  `act <t> gaze <yaw> <pitch> [<s>]` / `act <t> gaze off [<s>]` (eased over s seconds, default `kGazeBlend` 1.2 s;
  `st::gaze_at` is the rule, tests `[story]`), handed to the animator by `story_player_look` (player_body.cpp). The player
  actor only (passengers are the NPC world's people).
- **intro.seq**: `actor ritler player ... outfit uniform gaze 60 -10`, and at 21.4 s a slow turn on to 67 / -13 (his eyes follow
  something on the water). Both inside shots look at him from the aisle on his LEFT: with his head turned to the window on his
  right they show him in a three-quarter view from behind - his profile against the water (`build/trshot/uniform_uniform_run2*.png`,
  the AMD PC); his face front-on would want a camera on the window side.
- **Seen** (AMD test PC, two runs; `build/trshot/uniform_*`): the uniform in the bus, the seated look to the window in the
  intro's two inside shots (`uniform_uniform_run2_s0` wide, `uniform_uniform_run2` close). The name tape close up only
  offline (Blender, the drape's pose sheet: `uniform_blender_nametape_close.png`, `uniform_blender_sheet.png`, the tile
  `uniform_jacket_tile.png`) - the in-game front close shot was not captured (a picture-count slip in the run script).
- **Tests**: `[story]` (the keys, the acts, the look over time, intro.seq), `[mhpeople]` (find_outfit, belt), `[seat][net]`
  (the outfit on the wire).
- **Not done / not seen**: the NPC world's people never get `belt` (only the player's look reads it); the uniform has no
  first-person body of its own (the long sleeve's cuff at the eye was not looked at); one seam under the left armpit closed 1 cm
  short in the drape (`SEAM NOT CLOSED`, welded); the jacket has no sway file (the cook made none); a person's eyes on the
  MetaHumans are their face shapes' as well - whether the eye joints' share shows was not checked.
## Two reports after the thirteen new faces: grey eyes and skin, "a very little man in the bar" (2026-12-11, agent "cast3fix")
- **No eye whites, grey skin** - NOT the cast3 change (the atlas height code is right: `people.glsl` takes the atlas' size from the
  texture, `cast.txt`'s tiles 35 - 47 lie inside the 48 tiles of the 8192 x 12288 skin atlas). The owner's tree held the git-lfs
  POINTERS of the four `assets/people_mh/*.png` atlases (a sync without `git lfs pull`); `stbi_load` failed on them without a word
  and every MetaHuman was drawn with the 512 x 512 grey placeholder. Now `world_textures.cpp load_foliage_textures` says so in an
  ERROR line (`[people] ... is a GIT-LFS POINTER, not the picture: run git lfs pull`), and also when an atlas does not decode or is
  missing while the folder is there (`engine/mh_people.h is_lfs_pointer`; test `[mhpeople][lfs]`).
- **Every per-identity table covers kMaxIds** (audited for 48 -> 64): `state/people.h` PeopleState (bodies, heads, hair, hat hair,
  rigs, names), `player_body.cpp` g_mh_eye / g_mh_cast / g_mh_live / g_mh_tile / g_mh_names, `people_caps.h kMhGirths`
  (static_assert), `mh_people.cpp` pick tables, `sway_people.cpp`, `limb_guard.h` (kPeopleBuilds), the ray-traced kinds
  (`mh_outfit_rt_kind`); builds 7 .. 70 are held in a byte. No shader table is per identity. The new files are at the cast's size
  (every head's crown 1.88 - 1.91 model units, bodies 1.57 - 1.95, all rigs 27 extra joints, sway rows <= 150 of 152). Test
  "the repo's cast fits the engine's tables and the skin atlas" (ids < kMaxIds, tiles inside the atlas by its PNG header, every
  rig's eye drawn within the adult range).
- **The little man: NOT reproduced.** Two runs at the beach bar (21:30, and 18:54 with `VIBE_NPC_FAST=3` through the day guests
  going home, `VIBE_LOG_HEIGHTS=70`): every person drawn at scale 0.87 - 0.95; the lowest eyes (1.17 - 1.3 m) were people
  with their hips at 0.55 - 0.70 m (posture: dancing, bending), not small bodies. `VIBE_LOG_HEIGHTS=<metres>` now sets the
  range of that check, and its warning names the person's animation and mesh levels. Pictures `build/trshot/cast3fix_*.png`.

## Holiday and evening clothes; the hotel's guests (2026-12-22)

- **Five new outfits** for the existing identities (no new faces), data in `tools/character/garments/wardrobe.json`, cut from
  `patterns/`: `evening` (a satin dress to mid calf, `evening_dress.json`), `linen_f` (wide linen trousers and a camisole),
  `linen_m` (wide linen trousers and a shirt), `palm` (a printed camp shirt over linen shorts), `pareo` (a wrap over a bikini).
  Celeste and Asha got a bikini.
- **Who wears them where** is in `assets/people_mh/wear.txt`: wraps and camp shirts on the beach, all but the wrap at the bar,
  linen and camp shirts in the street. A new context **`hotel`** (`mhp::kCtxHotel`, `kDressHotel`) dresses the guests of the
  hotel: satin, linen, a jacket; no swimwear or sportswear.
- **Eight guests before the hotel's doors** (`hotel_cast.h` `terrace`, placed in `npc_world.cpp`): two who have just met, three
  off to dinner, a couple and one more waiting for a taxi.
- **`under_in`** (`wardrobe.json`: `{"linen_shorts": 0.02}`) lays an inner garment in, in metres, where an outer one covers it
  and up to 7 cm past its hem: wide trousers came through a moving shirt hem in a row of teeth. **`shoe_dye`** gives the
  wearer's own shoes one leather colour (the build's slippers are bright blue and red).
- The cloth of all of them moves: `docs/systems/animation.md` "One cloth, not ten strips".
- **A garment's inside is drawn** (2026-12-22; `pipelines_setup.cpp` the skinned pipelines cull nothing, `people.glsl people_surface`
  drops the back faces of all but cloth and darkens cloth's, `cube_skin.vert` counts what faces away 3 cm further off): under a loose
  hem one saw the street through the person. The 3 cm let the cloth behind win over patches cooked inside out (pockets, plackets,
  cuffs). Taking those patches out of the meshes was tried and tore the shirts: they lie several layers deep.
- **The inner garment goes on 7 cm under the outer one's hem** (`make_mh_people.py clear_of_hem`), whatever is left out as covered.
- **Cloth under other cloth left out of the cooked files** (2026-12-24, `tools/character/hide_covered.py`): the hidden layer came through the other when the body bent - red cloth through a football
  player's shorts, dark trousers through a sitting pilot's white shirt, a jumper through jeans. Triangles of a garment more than 2 cm in under another one are dropped, the rest of it there is pushed in up to
  1.2 cm; of a top worn in the trousers (`TUCKED`) nothing is left below the waistband. It works on `assets/people_mh/*.qchar` as they are and must be run again after a cook (`recook_bodies.sh` does); `kList`: whom it is for.
  A shirt worn LOOSE (the pilots', `OVER`) is the other way about: the trousers under it go. Those shirts also had folds pinched shut in the drape, which opened into dark slits when the pilot sat: `iron` smooths the short ones (the long ones are sewn: button strip, hem, pocket) and `even_out` spreads the step from the body's joints to the sway bones.
- The wardrobe atlas holds 97.5 of 100.7 M texels: the next few garments fit, a set like this one needs another row.

- 2026-12-24. Residents' faces differ in shape as well: nostrils, nose, bridge, lips, mouth, chin, lower face, brow and ears, from the person's own three shape bytes (`shaders/cube_skin.vert` `face_numbers`, `portrait_shift`). The player and the named roles keep their own faces.

## Dressed for the club; hair, brows and faces in the shade (2026-12-24)

- **The context `club`** (`mhp::kCtxClub`, `kDressClub`; rows in `assets/people_mh/wear.txt`): the guests of the party centre's club and restaurant, the queue at its door and the DJ (`party_dressed`, `levels/city/code/party_centre.cpp`). Cocktail dresses, satin, dark fitted shirts. Before, a third of them came in office wear and a third as they walk the street.
- **The outfit `cocktail`** (vivian, grace, ava, jelena, celeste, zuri): `evening_dress.json` variant `short`, cut close at waist and hip, a hand above the knee. `tile_of_base` lays a variant out on its base pattern's tile and `tile_of` (`wardrobe.json`) names it, so the wardrobe atlas did not change; `NO_PACK=1` cooks body files only. An identity has at most four further outfits (ilse is full).
- **`fabric sequin r g b`** (`people.glsl fabric_dye` 7): small discs that catch the eye's direction in turn; the colour is the glint's.
- **Hair**: soft strand edges near the camera, half of a card's direction taken from the way the hair falls (no patchwork of highlights), a third less colour in the pigment (`people_hair_tone`), thinner brows, moustaches and beards.
- **Skin**: less oil and a weaker sun highlight; by day skin, eyes and hair out of the sun take more of the place's light (`deferred_lighting.frag` "A FACE IN THE SHADE").

## Bald from behind (2026-12-24)

Mila, Yara, Marta and Magnus showed bare skin at the back of the head. A groom of two card groups was joined into one mesh though its two uv layers had
different names, so one group's cards got a single uv: a corner of the tile with nothing in it. `make_mh_people.py join_groups` gives every
group one layer of one name first. Mila, Yara, Marta and Magnus were cooked again (hair files only; the shapes did not move).
**To check a cast**: count the hair triangles whose three corners share one uv; Zuri's braids are modelled and have one plain colour, so all of hers do.

## Shoes of one's own (2026-12-24)

The cast's 152 outfits stand in few pairs of shoes, and the coloured ones were all alike: one pink flip-flop (about 45 outfits), one bright
blue slip-on (a policewoman's and a paramedic's too), a blue runner, a red canvas shoe. `shaders/people_shoes.glsl people_shoe_dye` gives
what is loud on a shoe the wearer's colour, one of eleven, and leaves laces, soles, straps and leather alone; a mirror shows the same
(`hit_surface.glsl`). Which colour: `mhp::shoe_colour(person, context, uniform)` - black with a uniform, at a till or behind a bar; quiet
leather at a desk; dark for an evening out; a sandal's colours at the beach. It travels in the look block's row 5 a (2 x number + freckles).
Nothing was cooked again. `VIBE_OLD_SHOES=1`: as before.
- **Nails** (same day; `people_shoes.glsl people_nails`): the skin pictures have none, but the skin map's specular marks them on every tile (0.84
  against 0.45 - 0.65). A bare nail is paler and glossier than the finger; two women in five wear polish, three in four at the hotel and the
  club (`mhp::nail_polish`, packed with the shoes: 2 x (shoes + 12 x polish) + freckles).
- **Spots on moving people** (same day): "A FACE IN THE SHADE" (`deferred_lighting.frag`) lifted the bounced light as much as the sky's. On somebody
  who moves that light has little history and is grainy: dark arms, legs and necks out of the sun were covered in spots. It is no longer lifted (a quarter of the lift still showed them faintly).
- **Beards and moustaches** (`people.glsl`, `beard`): thinner close by, whoever wears them, and in several shades from hair to hair and tuft to tuft.

## Hikers keep to the trails, in hiking clothes (2026-12-25)

The owner: "random people very far away in the forest. not realistic" and "people walking in the forest should wear hiking clothing and
gear". Hikers were put anywhere on walkable ground 140 to 320 m from a player. With the trails known (`npc::World::set_trails`, from
`trails::lines`) each belongs to one trail and walks it from end to end and back at his own side of the tread; every third goes with the
one before him. They are out from 7:00 to 20:30, are seen within 420 m, and never appear nearer than 130 m. Without trails (a world that has none)
the old way stays. `npc_people.cpp step_trail_hiker`; tests `[hikers]`.

`npc::is_hiker(look)` tells them from other civilians; they are dressed from the `hike` rows of `assets/people_mh/wear.txt`. Their
rucksacks, mats, bottles and poles are `assets/hiking/gear.mesh` (`tools/hiking/make_gear.py`: the straps are laid over each outfit's
own shirt), drawn on the skeleton by `people/hiker_gear.cpp`. The straps are fitted to the pose people walk in, not to the pose at rest
(`tools/hiking/walk_pose.txt`, written by the game: `VIBE_DUMP_HIKER_POSE`).

## Roots at the hairline, light on a face (2026-12-25)

- **Hard squares of light on faces**: the contact shadow's march (`deferred_lighting.frag`, `people_contact`) began at a place chosen by 5 cm
  blocks of the world. Calm on the ground; on a face a grazing sun was cut into squares on nose, cheek and forehead that slid over whoever
  walked. On people near the camera the start now goes by the pixel and the frame.
- **Roots instead of pepper** (`make_mh_people.py paint_hair`, `stroke`, `slant`): the hair painted on the skin under the hairline and
  under the brow cards was round grains. It is now thin strokes, the hairline ends hair by hair, and brow hairs rise outward. A brow with a
  bite out of it (Ilse, Kelvin, Grace: folded triangles) takes the missing piece from the other one.
- **Only the skins again**: `tools/character/recook_skins.sh <tiles dir> [<who> ...]` (`--skin-only`, 10 - 60 s a person, four at a time), then
  `tools/character/skin_patch.py <new tiles> <old tiles> [<people dir>] --write`. It touches the two skin atlases alone and never
  overwrites work done on the atlas after a cook. The old tiles are `mh_raw/_tiles`, the new ones `mh_raw/_tiles_roots`.
- **Everybody in pieces of somebody else at the first start after a new atlas**: that start shows the skin atlas at half size while its packed
  copy is made, and `people.glsl` / `hit_surface.glsl` counted the columns from the picture's width (2 instead of 4). They no longer do.
- **Hair in the shade** ("A FACE IN THE SHADE"): dark hair takes more of the place's light; a brown sideburn in the shade of the hair over it was black.
- **Pale linen with black smears**: occlusion (the fine one and the capsules) goes by the cloth's surface, not by its threads, and what is finer
  than ~8 texels in a garment's normal map counts for less than half.

## Work clothes, a hard hat, brow ends (2026-12-25)

- **Shop and hotel staff** (`wear.txt` `fabric staff r g b`): the fitted shirt drawn as a knit shirt, the collar in the accent, a small emblem on
  one side of the chest and a name badge on the other.
- **Technicians** (`fabric coverall r g b`, top and bottom in one colour): the accent on the collar, a zip under a stitched strip, two chest
  pockets with flaps, a name patch. Both are `people.glsl work_dye`: drawn at fixed places of the canonical body in the rest pose
  (`g_people_rest`; the figure faces -Z), so they fit every body, need no new cook and no texture.
- **A real overall** (2026-12-25; outfit `overall`: orlando, victor, jurgen, etta, sanne): `fitted_shirt.json` and `linen_shorts.json` have a variant
  `overall` each - a loose upper half with long sleeves that reaches well down into straight work trousers with a waistband. (Cut to end at the
  waist it rode up when draped and bared the waist; with the trousers sewn over it its hem pressed through as a ledge. So the trousers are sewn
  on the body and `hide_covered.py` takes the upper half away under the waistband.) New in a variant: `drop` (panels left out), `panel` (keys of
  one panel cut otherwise), `tile_of_base` with a variant's name. It uses tiles the atlas has: `MADE=.../_made_outfits TILES=.../_tiles_outfits
  NO_PACK=1`, `wardrobe.py -- sew|cook <who>@overall`, then `hide_covered.py --write <who>_body_overall` once. That
  also draws the upper half in behind the waistband (`draw_in`) and presses the gathers under it flat (`press`; one that had folded back looked
  like a hole). Both only for `kOveralls`. The reflective band at waist height is left out on an overall.
  The job `worker` (road works, quarry, pit) wears the same overall in high-vis orange (`.outfits` `for tech,worker`; `player_body.cpp` gives it the
  zip and pockets); the outfits `worker` and `worker_f` are no longer listed, their files are still in `assets/people_mh`.
- **The hard hat** was the soldier's netted helmet in white paint (21,687 triangles near by). `mh_kit.py hardhat` makes a smooth shell with
  three ridges, a lip and a peak: about 3,300, 700 and 180. `people.glsl` draws it as plastic (part 12 of somebody with a worker's bands).
  `tools/character/swap_hardhat.py` puts it into cooked bodies and leaves the hair under it out; a full cook makes the same hat.
- **Brows** ended by the nose in a straight cut. They round off there and thin out over 8 mm (`make_mh_people.py brow_under_cards`). The skin
  atlas now holds `mh_raw/_tiles_ends`: those are the old tiles for the next `skin_patch.py`.
- **To see them**: `VIBE_NPC_CAM=clerk,...` and `technician,...` (with `w-` in front: a woman).

## Under a skirt the leg goes on; a sleeve that was never on the arm (2026-12-25)
- **The leg under a hem** was cut off 2 cm above it: a step or a dance showed the jagged end. In `make_mh_people.py` the skin goes on 9 cm
  under a skirt's hem (`HEM_MARGIN`) and lies 6 mm deeper there (`HEM_CLEAR`). Only the skin of the 30 skirt and dress outfits changed, so
  only that went into the cast's files: `tools/character/graft_skin.py` (a whole recooked file would carry the texture places of the tiles
  on this disk, which may differ from the packed picture's).
- **Lukas's rolled shirt** (the DJ, and his linen outfit) had its sleeves crumpled ON the arm: the drape's log said SEAM NOT CLOSED under both
  arms, and it was cooked all the same. Sewn again with the sleeve set higher (`au` 9.5, `ac` 13 in the variant's `vars`, on him only). A
  drape whose log says SEAM NOT CLOSED with more than about 2 cm is not to be cooked: look at the garment standing still first.

## A line-up: the cast side by side (2027-01-01)

How different are they, and what is wrong with somebody? A street shows three at a time, from behind.
`VIBE_TEST_LINEUP=<frame>,<kind>[,<columns>[,<rows>[,<m away>[,<first number>[,<frames each>[,<degrees turned>[,<style>]]]]]]]]` stands
people in rows before the player (`people/cast_lineup.cpp`), each the person the game makes of that number; the next ones take
their place every so many frames, for a sheet of the whole crowd with `VIBE_SHOT_SEQ`. Kinds: street hiker office shop tech army
offduty police pilot medic worker beach bar lifeguard.

- `VIBE_TEST_LOOK_CAM=1`: they all look into the camera (faces). `VIBE_SHOT_NO_BODY=1 VIBE_TEST_HIDE=1`: without the player.
- `VIBE_TEST_POSTURE=<row>,0`: in a certain posture ([standing](../animation/standing.md)). `VIBE_TEST_PHONE=14|15`: at a phone.
- Whole bodies: 7 columns at 2.5 m; hands: 4 at 1.25 m, the camera down half a radian; faces: 4 at 0.95 m. A light spot without
  anything before them: the tennis court, (1609, 67, 4063), at eleven in the morning.

## Faces: moods, lips, lids, left and right (2027-01-01)

The owner: "facial expressions must be realistic". What a face does besides its expression is `src/engine/face_person.h` (plain functions of the person's number and a clock; `FacesSys::face_live` hands them to
`people/face_morph.cpp`, for the eight nearest faces - four before). `VIBE_OLD_FACES=1`: as before.

- **Nobody's face is the same left and right** (`personal`): one corner of the mouth higher, one brow further up, always the same one of that person. Scorn is one-sided: one corner in and up (muscles 12 + 14
  on one side). Whether people's faces are more lopsided than that in general is not settled: [for](https://pmc.ncbi.nlm.nih.gov/articles/PMC10525663/), [against](https://pmc.ncbi.nlm.nih.gov/articles/PMC2668537).
- **Never quite still** (`at_rest`): slow shifts of brows and lips, and every 10 - 30 s a habit: lips pressed, rolled in, pushed aside, a wrinkled nose, brows up.
- **Lips that speak** (`speech`): jaw and lower lip open, round, spread, and meet between two syllables. Chats (`npc/face_life.h`) use it for shaped faces, the bones' jaw further off.
- **The moods** (`face_morph_data.cpp emotion_weights`) follow the combinations of muscles found for them: sadness 1+4+15, anger 4+5+7+23, fear 1+2+4+5+20+26
  ([table](https://pmc.ncbi.nlm.nih.gov/articles/PMC7264164/table/T3), [table](https://pmc.ncbi.nlm.nih.gov/articles/PMC7403199/table/T1)). A smile takes 0.50 - 0.67 s to come
  ([Frontiers 2018](https://www.frontiersin.org/journals/psychology/articles/10.3389/fpsyg.2018.00202/full)).
- **Blinks** (`character_animator.cpp`): the lid is down in about 80 ms and takes more than twice as long to open ([closing is the quicker half](https://pubmed.ncbi.nlm.nih.gov/18565090/), [the lid's
  speeds](https://www.frontiersin.org/journals/systems-neuroscience/articles/10.3389/fnsys.2023.1242654/pdf)); 17 a minute at rest, 26 in a conversation, 4 - 5 while reading
  ([count](https://pubmed.ncbi.nlm.nih.gov/9399231/)): `tuning.blink_rate`. A large shift of the gaze often takes a blink with it.
- **The eye** (`shaders/people.glsl people_mh_eye`): the iris lies behind a cornea that bends the view, the pupil goes with the light, the white is greyer and darker under the lid. `VIBE_OLD_EYES=1`.

To look: `VIBE_NPC_FACE=<mood>,<step>,<frames each>` with a line-up, `VIBE_TEST_CHAT=1` (any two together chat all the time), `VIBE_LOG_FACE=1`. Photograph lips at 20 pictures a second: five a second is the
syllables' own rate, and the mouth looks shut in all of them. Cost: 0.09 - 0.14 ms of the GPU for three faces; 28 people before the camera take the same frame time with and without. Tests: `[face]`.

## Light on people (2027-01-01)

The owner: "can we improve lighting on the characters as well". Measured: the same cheek at 15:00 was 13 times as bright in the sun as in the shade (a real one some 5 - 6), and the shade was purple-grey; in the mall
by day people were silhouettes before lit walls. In `shaders/deferred_lighting.frag`:

- people get nearly all of the light the ground and walls throw back (`gi_strength` is an artistic three tenths for the world): all of it out of doors by day, four fifths in rooms and by night. Not where there is black
  light (the club: its dark figures are meant);
- "A FACE IN THE SHADE": more of the sky's light for skin, its blue drawn two thirds to a warm white (hair by the same step, or grey hair is sky blue), a little for cloth;
- white cloth stops at about 0.6 of full brightness (`people_surface`), so that its folds are seen at noon.

What stays dark is what the light really does not reach: with the floodlights behind them, faces on the court at night are against the light. To look: `VIBE_PEOPLE_CAPS_DEBUG=3` (the bounce alone, times four; skin is not to
be read there, the blur of the skin adds to it).

**A face in the shade, sunlit arms** (2027-01-02, `deferred_lighting.frag`): skin out of the sun by day gets more of the light that comes back from the ground and the walls. Measured on
one person: a shaded cheek 0.059, now 0.096, beside a sunlit forearm of 0.45.

## Everybody a face of his own, in uniform too (2027-01-01)

`player_body.cpp base_people_look`: the change of skin, brows, lips, nose and hair colour that made one identity into many (`mh_people.cpp portrait`) went only to people in their own clothes: two officers on a corner were twins. Now
uniforms have it too (not the General, the escort and the bartender, who are somebody), and everybody is up to 3 % taller or shorter and 4 % broader or slimmer. Hair goes grey only where it was going grey.
`VIBE_OLD_CAST=1`: as before.

## A face from many, and body types (2027-01-01)

The owner: "can we make a human system to have randomized faces, body types etc? It's a bit too similar right now". The cast has 54 identities
on 50 heads; a street of thirty people showed the same ones several times. Nobody new was made: each person is now put together from the cast,
by his number - the same on every machine and every time he is seen.

- **The skin** (`src/engine/face_mix.h recipe`): all heads share one picture layout, so a person can wear the skin of another of the same sex,
  with the hair colour that goes with it (a third keep their own). Head and body skin are one tile: both change.
- **The face**: nose, jaw with the mouth, and cheeks with the brow each come from somebody, most of them from whose skin he has, so creases lie
  where the face has them. `tools/character/face_fields.py` writes `assets/people_mh/faces.mix`: per head a field "how far from the mean
  face" over the mean face's place, and one that goes from a place on this head to the mean one. `facemix::bake` makes of a
  recipe one small field of moves over a box round the head; `shaders/face_mix.glsl` reads it in `cube_skin.vert` for the head, eyes, teeth, brows
  and beard, before the expressions and the bones. The eyes go one way as a whole and at most 2 mm; nothing goes further than 12.5 mm.
- **The haircut**: that of somebody else of the same sex, carried over from head to head by a second field, or cropped (13 % of the men). Who has hair
  on chain bones or braids keeps it to himself. With a hat or a helmet: his own, cut for it. A hair file's beard comes after the
  hair of the head (`.qfb`), so a beard is worn or left out on its own.
- **The body** (`src/engine/body_type.h`): more or less fat (belly, flanks, hips, seat, thighs, upper arms, neck) and muscle
  (shoulders, chest, back, arms, calves), as the trade asks: a soldier slim and strong, an officer up to a little heavy, a passer-by anything.
  A third field over the body at rest, straight out from its middle and as much for the clothes as for the skin: what lay outside
  stays outside (`tests/test_body_type.cpp`). Hands, shoes and joints stay. The ray-traced copy (`skin_rt.comp`) has the same field; the limb guard, a free
  arm and a resting hand know his thickness (`FaceMixSys::flesh`). A full body has a full face.
- **On the card**: `people/face_mix.cpp`, scene binding 91, 192 people of 146 KB; a worker bakes one when he is first drawn, until then he is as
  the cast made him. Row 93 of the palette says where his fields are.
- **Who stays himself**: the General, his escort, the bartender who talks, the player.
- **Uniforms**: trousers under an officer's or a medic's shirt are dyed navy or green whatever cloth they are (`people.glsl`), with dark socks; six more
  of the cast wear a sewn police shirt (`wardrobe.json`).
- To compare: `VIBE_OLD_FACE_MIX=1` (the cast as it is).

## Clothes that stay outside (2027-01-01)

The owner: "focus on making the clothing really fit correctly ... And no clipping". What came through a garment was mostly something nobody should have seen at all:

- **Trousers under a loose shirt** (`tools/character/loose_tops.py --write`, every body): the button, the belt, the drawstring lay a few millimetres under the cloth and
  showed as a dark triangle in a white shirt as soon as somebody breathed or had a belly. It finds the tops that hang over what is under them (220 of 493 files),
  takes away what is further up than 4 cm inside the hem, by the way round, and lays the rest 4 mm inside the top. Running it again changes nothing.
  The other way round (2027-01-02): a top worn IN the trousers lies inside them from the waistband down (it came through in patches: harper, novak, celeste), splinters of a waistband that
  stand up go (nadia), and so does what was left of an undershirt under a soldier's closed jacket (a dark slit over the belt on all of them).
- **Skin under the cloth** (`tools/character/covered_skin.py --write`, every body but the player's own): the patches the cook had left on the shoulders and down the
  thighs (329 files). 6 cm from an opening it is gone, 12 cm below the hip (one looks up a wide leg of somebody sitting). With `--shard=i/8` all of them take 4 s.
- **The tops of the shoulders** belong to the HEAD's file, which every outfit shares. Under a shirt with sleeves that skin lies 3 cm deeper (`shaders/cube_skin.vert`; from
  where on, in the palette's row 93 z: `people/stances.cpp` Ridge measures it per outfit; 0 for a dress with straps). `VIBE_OLD_SHOULDERS=1`: as it was; `VIBE_LOG_SHOULDERS=1`: the list.
  The back of the neck under a collar the same way, up to where that outfit's collar covers it (row 93 w, `Ridge::nape`).
- **Hands on the clothes, not in them**: a shirt's hem hangs on joints of its own (`engine/sway.h`) and was left out of the surface the hands are laid on, so hands folded low went
  under it. It counts now. And a posture is worked out again when the body's own shape and the clothes over it are known (`anim/stance_layer.cpp` refit): that is a moment after
  somebody appears, and until then a heavy man's hands stayed in his belly. To see one posture on everybody: `VIBE_TEST_POSTURE=<row>,0,0`.
- **Hair on the skin** (2027-01-02, `tools/character/head_maps.py` -> `assets/people_mh/heads.map`): hair is cards with strands on them, and what is painted on the skin under them was one cook's
  guess at one person's hairline. Under another's haircut (and under many a one's own) the paint came out from the cards as a strip of strokes over the forehead; between a beard's cards the bare cheek
  showed; eight chins had a stubble painted on, square below and coarse. All heads share one picture layout, so a place on one is known on all: the tool works out small pictures (96 x 64 bytes) of where
  each haircut and each beard covers the skin, and where each skin has hair painted. `cube_skin.vert` reads them per vertex (they lie behind the faces' fields, binding 91; whose they are stands in the fraction of look
  row 0's w, `FaceMixSys::grown`), and `people.glsl people_mh_surface` takes the paint off - forehead from lower down the same picture, a plain chin of the cast in the colour of his cheek - and
  lays the hair's colour on the skin where the hair he wears grows, close by with single roots. A full beard has a day's growth round it. Who is cropped gets the hairline of one of seven men; who has a painted chin
  and no beard a day's growth of the cast's own shape. Fair and grey hairs are never lighter than the skin they stand on (a grey stubble was shaving foam). Run the tool again after a cook that touches heads, hair or skins.
  A haircut that suits nobody is left out with `NOBODYS` in `face_fields.py` (Magnus's: a fringe, a bun and side locks over a full beard).

- **Holes** (`tools/character/close_holes.py --write`, 2027-01-02): a triangle or two missing in a garment was a dark spot on somebody's belly. It finds every ring of at most 14 edges
  and 3.5 cm (at most 6 edges: 6 cm) that belongs to one triangle only and closes it between the vertices that are there: over 1000 holes. Small pieces that are open by themselves (a button's
  back) stay. And the folds: the thinning had pulled some 2000 corners over their neighbour, so a triangle lay inside out - black on a striped shirt. Such a corner goes back between those
  round it. One pass leaves what lies next to a corner it moved: run it until it says 0 (recook_bodies.sh does).
- **Seams** (the same tool, 2027-01-02): a garment is made of panels, and a seam between two of them was closed only while he stood still. Where one side has a point halfway an edge of the other, the
  point follows its own bones and the edge runs straight: thin dark slits at both armholes, along a hem's rib, over a hip, as soon as somebody walked. Both sides have each other's points now
  (6200 points in the five worst people alone), points a hair apart are one place with the same bones, and where two edges lie up to 5 mm apart a strip of cloth goes between them. Open seams per
  person: 1.6 -> 0.5 m (stitches, ribbons of a millimetre with the cloth under them, are not counted).
- **The coarser levels are made of the finest** (`tools/character/thin_clothes.cpp`, target `vibe_thin_clothes`): they used to be thinned panel by panel - a notch in the hem at the hip, open seams down the
  legs, stripes and checks that ran crooked on everybody drawn lower than 300 px. Thinned as one cloth now, every vertex one of the finest level's: seams open 2.1 -> 0.3 m at level 1 and 1.8 -> 0.1 m at level 2, buttons and
  pockets where they belong. Triangles of cloth: level 1 2640 -> 2570, level 2 870 -> 950.
- **Skin through the coarser levels** (`covered_skin.py`, `inside()` and `over_neck()`): where the finest level has cloth over the skin, a coarse one's big triangles may not cut through it: the body's
  skin goes in (3 cm at most), or out where nobody misses it; over the neck and the top of the chest, which are the head's, the cloth is laid over. 17000 places -> 1400, those at the ends of sleeves.

**After a cook**: `PY=<python> BODIES=<dir> bash tools/character/finish_clothes.sh` does all of this in the right order for every body, in two minutes (build `vibe_thin_clothes` first).
Look at all three levels: `VIBE_MESH_LOD=<0|1|2>`.

## Cloth that is simulated (2027-01-02)

The owner: "with advanced physics". The clothes of the nearest people hang, lag behind and fold, on the card: `src/engine/drape.h` (the net of one outfit: a particle where its
vertices meet, the neighbours in order round it), `vk_engine/people/drape_people.cpp` and `systems/drape.h` (who, and the buffers), `shaders/drape.comp` (the work), `cube_skin.vert` (adds the result).

- **Who**: up to eight people drawn with their finest mesh, higher than 300 px; it fades in up to 380 px. Everybody else's clothes are as they are skinned.
- **How far cloth can go** is known per vertex (`assets/people_mh/cloth.room`, made by `tools/character/cloth_room.py --bodies=<dir> --write`): inward to the body or the shirt under it,
  outward to what is worn over it. The throat and what lies under a collar are the head's file, and count too (the wind blew collars into the neck). So a tight place stays where it is, a loose one moves, and nothing goes through the skin. What lies on a garment (a button, a pocket) goes along with it.
  Under the dog tags' chain (off duty) the cloth may hardly come out, or it swallows the chain.
  The whole body under the clothes is not in the cooked files; `tools/character/bare_body.py` makes it from the exports (never into git).
- **A step**: 1. every particle is skinned (its target) and moved on by its own speed, its weight and the wind; 2. four rounds: edges keep their length (stretch stiff, squeeze soft: that makes folds),
  neighbours resist bending, the room is kept, and the arms press the cloth in by up to 12 mm; 3. speed, normal and the move for the vertex shader.
- **Seams**: a garment is a few pieces that only lie against each other. Simulated each by itself they came apart (a hoodie's shoulder). An edge within 1 cm of other cloth that is 3 cm or more away
  along the cloth is sewn: it goes along with the triangle it lies on (`drape.cpp`, `Net::sewn`). A loose hem is not.
- **What it costs** (RTX 4080, five people close by, 23 000 particles): 0.19 ms; with nobody that near nothing. Each particle knows from step 1 which arms are near it. Eight rounds
  look the same and cost 0.25 ms.
- `VIBE_NO_DRAPE=1`: without. `VIBE_DRAPE=<spring>,<drag>,<squeeze>,<bend>,<rounds>`: its numbers. `VIBE_LOG_DRAPE=1`: who is in it, and its time. Tests: `tests/test_drape.cpp`.

## People's normals stand upright; no facets in the light on cloth (2027-01-02)

A jagged line ran over a shirt's shoulder, and faces came out flat. `cube.frag`'s softening of the corners of the world's walls and floors (it bends a normal near a brush's edge) ran on people too: everybody's
normals over some 0.4 m were tilted about 20 degrees up - faces, hands, hair, cloth - and sprang back where they pointed up the most, which was the line. Not for people any more. With it:

- cloth's fine shade (`people_ao.glsl`) asks with the mean normal of a centimetre round, and with the surface's own: no triangles in the shade;
- the sun's ray for cloth seen at a slant starts 25 cm towards the sun (`dl_vis.glsl`): the ray-traced copy of a body is coarse, and its triangles drew themselves on the shirt;
- the bounced light's cells blend on people where a neighbour has no value yet (`irradiance_cache.glsl g_ic_blend`) instead of one cell's light in full.

- the normals of the cloth themselves are worked out again (`tools/character/smooth_cloth.py`, in `finish_clothes.sh` after the seams are closed): a garment came with them split at every seam of a panel or of its
  picture, 10 - 30 degrees apart on cloth that is smooth. The two coarser levels take theirs from the finest.

How such a thing is found: show a term's contours (`fract(x * 16.0)`), not its grey level. `VIBE_OLD_PEOPLE_LIGHT=1` has the tilted normals back.

## Strands (2027-01-02)

The owner: "work on shaders of hair, so it's realistic looking". The hair is cards with a picture of strands. What was wrong was the picture first, then the light:

- **The strands** (`tools/character/hair_tiles.py <raw exports> --write`, into the wardrobe's hair, beard and brow cells; nothing else in the atlas changes). The groom's picture has a dozen to a hundred strands a card.
  Spread until no background showed through, each was a worm a millimetre wide, all of one shade: bent wire. Now the groom's strands say where hair is and which way it runs, and fine hairs are
  grown along that way over the whole lock: whole in the middle, hair by hair at the sides and tips. In the picture: red the shade (a strand on top lighter, between them darker, roots
  darkest), green a number of its own per strand, blue how far on top it lies, alpha the coverage; in the normals' picture red and green the direction, alpha the place from root to tip.
- **Five haircuts had another picture's strands** (`Hair_S_Clean`, `Hair_S_BrushCut`, `Hair_S_UpdoBraids`, `Hair_S_UpdoBuns`, `Hair_S_SideSweptFringe`): the cook took the first card picture in a person's folder, which is the goatee's or the
  brows' where there is one. The tiles are made by name now, and so does `make_mh_people.py`. After a cook of heads or hair, run `hair_tiles.py`.
- **Each strand for itself** (`people.glsl`, STRANDS): by its number the scales of its skin lean a little more or less toward the tip, so the band of light breaks up hair by hair; and it has more
  pigment or less (`people_hair_pigment`): browner and fairer hairs in one head, tips a little lighter, and grey hair is white hairs among dark ones. Far off the numbers average out.
- **The light** (`people_light.glsl`): the white light off a strand's skin was held down to 0.35 of its share because it lay as one band; 0.60 now, and narrower. In the shade a hair mirrors the whole ring of
  directions round it, so the sky over it counts as well as what is straight out (`people_hair_env`, `Ru`): black hair in the shade was a black hole. A lamp behind a head lights no strands in front any
  more, as the sun did not (`people_hair_sun`): a floodlight made a brown-haired man blond.
- **Shorn heads**: skin shows between the short hairs (`people.glsl`, the hair that grows on the skin), and the last strokes of a hairline that is only painted on the skin are gone from the forehead.
- **Cost**: 16 people filling a 2560 x 1440 picture, four runs each way: 25.31 ms before, 25.36 after (the light of all of it, `deferred_lighting_main`, + 0.13; people's draw and shadow rays - 0.08).

## Shadows that start at the shoe; guns in the shadow (2027-01-02)

Close up, people stood beside their shadow: in rags round the ankles, and 15 cm of sunlit ground between a shoe and its
shade. Three causes, each found by taking the others away:

- **The ground's rays looked through bodies.** A ray that met a body's copy within 15 cm of its start went on through it, a
  rule of 2026-11-29 against blotches on people's own skin. It also held for the ground, a floor, a chair. `dl_rays.glsl
  g_rq_off_people` (set by `dl_surface` and `refl_trace.comp`): from anything but a person a body always counts.
- **Seams came apart.** `skin_rt.comp` pulls the copy 1.2 cm into the drawn body along its normals; where a place has two
  normals it became two places, up to 3 cm from each other. `body_rt.cpp pack_pull` gives every place one way to go (the
  mean), packed above the bone numbers of the card's copy; the normals stay as they are, mirrors shade with them.
- **Thin things turned inside out.** A shoe's collar and its lining went through each other and stood round the ankle as a
  loose ring. Nothing goes further than a third of the way to a side that faces the other way; a sole is not lifted.
  Worked out at the start, 32 ms on six threads.

`render/gun_rt.cpp` (`GunRtSys`) puts **the guns people hold** in the ray-traced scene, one fixed structure for each kind (14.6 MB in
all), placed as `draw_viewmodel` places them: whoever aimed threw the shadow of empty hands. The gun now also shades the hand
and the sleeve under it. Not there: the tablet, the torch, a magazine on its way, what people carry (bags, boxes, phones), and the
player's own gun while he looks through its sight (it is drawn a little aside then). `VIBE_NO_GUN_RT=1` compares.

Cost, 16 people filling 2560x1440, two runs each: 25.28 and 25.05 ms before, 25.17 and 25.31 after.

## Many people: levels of detail, programs of their own, seen from further off (2027-01-02)

The owner: "We need many people and still high fps", "proper lod for people".

- **How many, how far**: 128 bodies are out at once (`kNpcBodiesOut`, `npc_world.cpp`; 40 before), who is in view chosen first and then the nearest, up to 260 m (`kNpcBodyReach`; 150 before) and down to 5 pixels tall
  (`kNpcLeastPx`; 14 before: a hundred metres at full HD). Under 14 pixels somebody is posed one frame in four (`kNpcSpeckPx`). Nobody goes home or comes back within 200 m before one's eyes (`npc_town.cpp`).
- **The mesh by its error on the screen** (`engine/skin_lod.h`, `[skinlod]`): under the three cooked files each mesh has up to six shorter index lists over the same points, each about half the last, with the largest distance it is off
  in metres. `draw_player_body` takes the shortest list that is under 0.6 pixel (`kPx`) off where he stands, so a change of level is never seen. Steps never merge across a seam of the pictures or of two joints' weights, and a mesh
  keeps nine tenths of its surface. A head may be off by a seventh of that only (`kHeadPart`): a lip or a lid three millimetres back is under a pixel too, and the teeth and the whites of the eyes shine through it at night. Short hair is hundreds of loose cards that no simplifier can merge: of those a level keeps one card in 2, 4 or 8, each larger by the root of it, as extra points at the end of the file.
  The lists are made by the workers after the start and kept in `cache/skl_*.bin`. `VIBE_NO_SKIN_LOD=1`, `VIBE_SKIN_LOD_PX=<px>`; `[.skinlodcast]` prints the cast's levels.
- **Programs of their own** (`shaders/people.frag`): a person was drawn by a build of `cube.frag` that had the kits' materials, wounds, soot, race gear and the sharks in it, and wrote its depth itself. A card sets registers aside for the
  longest way through a program whichever way a pixel goes. Now a whole, living person of the cast has a program a tenth of that size, and who is under 90 pixels a metre (9 m at full HD) a simpler one still, with
  `cube_skin.vert`'s `VIBE_SKIN_FAR` - but for the eight nearest, whose faces have their shapes (face_morph.cpp). One source for all of them: `people.glsl`, where `PEOPLE_LIVING` leaves out what only the large program draws and `PEOPLE_FAR` what is finer than a pixel. Who is wounded, burnt or in race gear goes
  to the large one. `VIBE_ONE_PEOPLE_PROGRAM=1`, `VIBE_FAR_PEOPLE_PX=<px a metre>`. With the cloth held still the near program's picture is the old one's.
- **Lit by programs of their own**: rendering.md, "One program a kind of surface".
- **The shade between people by screen tiles** (`engine/people_caps.h tiles_of`, binding 30 of the lighting's set): every pixel asked all twelve nearest people's capsules; now a 32 x 18 grid says which people can reach a tile, and 24 people
  are in it. `[peoplecaps]`.
- **Their bounce light rests**: a person's pixel whose light has settled traces its ray every other frame, in blocks of 16 x 16 pixels (`gi_rest`). A person has one ray a frame, the rest of the world eight: the
  guards against a single bright ray are made for eight, and with one they threw the light itself away (at night by a floodlight a face was a fifth darker). A person keeps the plain mean of his rays (`one_ray`).

**To look at after a change here**: film the way up to a crowd, with and without (`VIBE_SHOT_CAM=dolly,..` at `VIBE_TEST_LINEUP=..`), not stills alone: half the heads were drawn 1.4 times as large or without their skin
between five and fourteen metres (a head with many loose hairs in its brows was thinned as a haircut is), and four stills had been looked at and passed. `[skinlod]` now goes through every head.

A new effect on people goes in `people.glsl`. Ask first whether everybody has it: if not, it goes behind `PEOPLE_LIVING` and its wearer to the large program (`player_body.cpp`, "WHOSE PROGRAM").

## Close up: brows, lashes, eyes, sockets, foreheads, yarn (2027-01-02)

"Making them photorealistic" (the owner). Looked at on four faces at arm's length; each flaw had a cause of its own.

- **Brows of dark crumbs (20 of 48 heads)**: `make_mh_people.py` cooked the brow cards with the light map's uv layer, so a card showed 8 texels somewhere in the strand sheet instead of its tuft of 126. It takes `UVmap_0` now.
  The heads as they stand were repaired in place by `tools/character/brow_uv.py <folder> [--write]`: it finds each corner's right uv by its place in the light map's layer. That layout differs from person to person: the
  folder holds both layers of everybody's raw cards (`<who>-<type>_<lod>.npz`), and a head that matches none within 0.0006 is left alone.
- **No lashes**: they were there (125 cards a head), but the lashes' tile is so small that a hair covers a third of a texel: under the cards' threshold. Brows, lashes and a beard's edge take the whole range of
  thresholds now, lashes at 1.8 times their coverage: a hair thinner than a pixel is a part of it.
- **No light in the eye**: the spot stood 57 degrees up, behind the upper lid. 27 degrees now, a little to the sun's side, a millimetre wide. The iris' lower half glows (the cornea gathers the light there), and dark brown is lifted to brown.
- **Black sockets** (`deferred_lighting.frag`, "SKIN LIGHTS SKIN"): the occlusion rays, the capsules and the depth picture all see the same hollow; multiplied and squared they left a tenth. For skin mostly the darkest of the
  three counts, not squared, and what the skin round a hollow throws back is added in its own colour.
- **A woven pattern on high foreheads**: where painted hair is replaced by forehead, a strip of 3 cm was turned over and over up the head, blotches, veins and all. The forehead's broad colour goes on upward now, and only the pores repeat.
- **Rubber clothes** (`people.glsl people_cloth_close`, the near program only): a garment's picture has a texel of one or two millimetres. Yarn of a millimetre and crumples of two and five centimetres, in the rest pose's metres so
  that they sit still on the cloth; each goes out before a pixel is half its size. Shoes have none.
- **A peak on the shoulder** (`drape.comp` stage 1, "ON THE SHOULDER"; seen with an arm folded across the chest in a jumper's wide mesh): what lies on the collarbone joint stands out from its neighbours no more
  than a shallow crease, and no sharper over them than at rest. It was the simulated cloth: `VIBE_NO_DRAPE=1` had a round shoulder.
- **Zigzag button strips, collars and hems** (`engine/cloth_lines.h`, as the mesh is read; `[clothlines]`): the raw garments' points lie 2 - 3 mm beside the line. Lines along which cloth turns sharply or ends are evened out along
  themselves, 4 mm at most; corners stay. No file changed.
- **Where a haircut begins** over the forehead and the temples the cards' roots come out hair by hair (`people.glsl`, near program).
- **Purple caps on shorn heads** (`people.glsl`, "the hair that grows here"): the grain of short hair went out by the slope of the picture on the screen, one number a triangle - rings over the skull; it goes by the distance and the
  round head now. And the edge light on dark short hair is the hair's colour, not the blue sky's (`deferred_lighting.frag`, `shorn`). A day's growth on a jaw has hairs in it, not an even grey.
- **Blue teeth, slate brows**: teeth and brow cards (materials 17, 18) get the same warm shade as skin and hair ("A FACE IN THE SHADE"). By night a face before the floodlit turquoise court is grey: that is the court's light on
  skin, left so (1.7 times the bounce made 7 %).
- **Where a haircut begins** (`src/engine/hair_line.{h,cpp}`, 2027-01-02): over the forehead and the temples the cards began all at once, the edge of a wig. As a haircut is read, the head is looked at from its middle, what the
  hair covers is filled in on a grid of 2.6 mm, the bare face is what can be reached from between the eyes, and each point within 15 mm of it gets how near it is - as the length of its normal (1 + 4 x), as the mouth's depth does.
  `people.glsl` leaves out hair by hair by it, and the short roots painted on the skin show between. Cards lie about six deep there: half of each taken away is not seen, it takes five of six. Only in the near program.
- **Buttons** (`cloth_lines::buttons`): of the 346 eight-sided buttons of the finest level 73 had kept their underside and lost their face, 139 hung askew; what one saw was a white rim with cloth in it. Each is made anew as the
  garment is read: on the cloth under it, 11 mm across, 2 mm high, with that cloth's weights. `straighten` leaves pieces of up to 30 triangles alone (it made them pointed).
- **Patches that lay inside out are turned** (`cloth_lines::turn_patches`, 2027-01-02): in some fifty made garments the button strip (and some chest pockets) had its outside inward, 2 - 3 mm up from the shirt. The inside of cloth
  counts 3 cm further off (`cube_skin.vert`), so the shirt was drawn there between two bright little walls. A piece - split from the shirt by where its picture goes on, half of the strips are sewn to it point for point - is turned
  when at least 0.4 of it looks at the body and most of that has the shirt's outside under 8 mm below it and nothing over it (measured: strips 0.66 - 0.69, no sleeve or collar near it). Its normals get 5 long and a button's 8:
  `cube_skin.vert` counts such cloth 5 and 9 mm nearer, or the shirt's wide triangles come through the strip over a round belly. Left: a small crease with a hairline in one blue shirt's strip, folded so as it was made.
- **Pleats are ironed, cloth that lies on cloth lies on it** (`cloth_lines::iron`, `cloth_lines::lay_over`, 2027-01-02). A rolled-up sleeve looked torn - black slits with bright edges - just above its band. It is neither the band, nor
  the simulation, nor the relief map (each looked at in turn: the tear stayed the same to the pixel): made cloth bunches up over a cuff and folds double over itself, and thinned out such a pleat is a dozen triangles that look at the body.
  `iron`: a place up to 17 mm wide and 40 cm2 whose triangles look the other way than the cloth within 3 cm ALONG it, with cloth going on all round it, is evened out (20 mm at most) until none does. Around a point in the open does not do:
  a garment of two walls (an outer and a lining joined at the hems) looks both ways everywhere - those are left alone, as are hems turned under (beyond the fold the cloth goes on the same way) and collars.
  `lay_over`: a piece of 8 - 450 cm2, six tenths of it with other cloth's outside within 6 mm under it (48 of the 164 bodies: bands, pockets, straps), loses what is folded back under it, its edge runs in a line (12 mm at most, a pocket's
  corner stays) half a millimetre over the cloth, and it takes the bones of the cloth under it (they differed by 0.04 - 0.13: with the elbow at 90 degrees a tenth of the band sank 1 - 3 mm into the sleeve). One that lies there inside out
  (a woman's rolled sleeves) is turned, as `turn_patches` does on the trunk. The simulation's net is still built from the file: it only adds its movement.
- **What thinning left in the cloth** (2027-01-02; 165 bodies). (1) 3696 points had a normal against every triangle round them: lit from the wrong side, and
  `cube_skin.vert` took them for the cloth's inside and let the skin win - a hole in a strap. `cloth_lines::stray_normals` gives them their triangles' direction.
  (2) 4455 triangles have their corners in two parts of the picture, and everything in between lay squeezed on a few millimetres (light dashes and wedges). Only
  275 can be made whole with another copy of a corner, so `people.glsl` (near program) knows them by their texels per metre, over 6500, and makes plain cloth
  of them: dyed, or the colours hereabouts when the cloth is printed. (3) The edging strips of the tank top were white whatever its colour: `cloth_lines::edging`
  shows them the ribbed front of it, and its row of undyed dots is dyed.
- **Skin under cloth counts further off** (`cube_skin.vert`, 2027-01-02): 7 mm on the trunk, 18 round the neck, where the head's file stands up to 11 mm out of a
  collar or a strap. Only the depth moves. In front it stops at 1.49 m (rest pose), beside and behind the neck at 1.55: with 1.58 in front the lower lips went
  behind the teeth.
- **Checks and stripes are as sharp as the screen near by** (`people.glsl`): what is dyed and what is not ends within a pixel when the picture is magnified.
  Light comes through thin cloth, so a garment's inside is no longer near black (`kPeopleInside`, `deferred_lighting.frag`). All of this together: 0.05 - 0.09 ms
  with 112 people close by (people's drawing pass 1.15 -> 1.20 - 1.24 ms, 2560x1421).
- **Soldiers** (2027-01-02). Vest, pouches and helmet cover are olive drab (`people.glsl`, one tile of the wardrobe: its picture has cream webbing on black
  mesh, 30 to 1). The shirt's collar under the jacket is olive too, not a passer-by's colour (`player_body.cpp`). `tools/character/helmet_hair.py`: no hair
  through the helmet, what hangs out below its rim stays; run it after those three's hair is cooked, then `head_maps.py`.
  **They looked odd because of the shape of their kit** (the owner): a vest 51 x 43 cm at the waist over a jacket of 42 x 34, like a bell, and a helmet that sat on top of
  the head. `src/engine/kit_fit.{h,cpp}` refits both as the body is read, before anything of `cloth_lines.h` (the files stay as cooked): the vest lies about 1 cm off the
  jacket, each pouch moves in one piece with the cloth behind it, the helmet is wider, sits lower at the sides and the back and stays over the brows in front; what thinning left of the
  shirt's collar stood up beside the neck in splinters and is left out. They also stood with folded arms through their pouches: a soldier takes only postures
  that go with a vest (`Ask::kit` in `npc/stand_pick.h`), nine of them his own and taken from film ([standing.md](../animation/standing.md#soldiers-on-guard-from-film-2027-01-02)). The camouflage has
  a texel for every 2 mm; `people.glsl` sharpens what differs from round about, or the blots run into one another close by.
  Judge people like these from 4 m or more: from 2 m a wide lens makes the head big and the legs short.
- **Issued boots** (2027-01-02): black all over for soldiers as for other uniforms, sole too (`player_body.cpp`, `mhp::shoe_colour`).
- **Bare arms, legs and chests** (2027-01-02; `people.glsl limb_skin`, near program only, not in mirrors): one even pink until now. The outer side of the arm is browner than the inner, elbows, knuckles and knees are redder, there
  are soft blotches, freckles in clusters on some and here and there a mole; men have hair on forearms and shins, and some on chest and belly, each his own share (`mhp::limb_hair`, 0 a woman, 1 - 4 a man).
  Freckles and hairs are left out where a pixel is over 3.2 mm. With 112 people close by the people's drawing pass went from 1.24 to 1.29 ms (before freckles had that limit; not measured since).
- **Swimming trunks** (same day; `people.glsl swim_trunks`): the men at the beach wore denim shorts, all alike. Eight colours, plain, striped or printed, with a waistband and a cord (`mhp::swim`, 1 - 16). Nothing was cooked again.
  A woman's top in a brown or a pink looked like no top at all from a few metres: such a colour becomes a blue of the same depth (`mhp::not_like_skin`).
  The look block's row 5 a now holds five things: 2 x (shoes + 12 x (polish + 7 x (hair on the limbs + 5 x trunks))) + freckles; `people_shoes.glsl` takes it apart.
- **A line along the lashes** (`people.glsl`, near program, 2027-01-02): the edge of the upper lid is dark where the lashes grow, the lower one faintly; men and women alike.
  Without it an eye stood in the face without an edge. Brows of dark hair are 1.3 times as strong as the picture has them (were 1.9).
- **A fringe does not grow on the forehead** (`head_maps.py hairlines`, 2027-01-02): the shade of hair on the skin ended 2 cm above the brows under every fringe,
  in a brown band with a step. Hair that grows lies within 3 mm of the skin and a fringe hangs 4 - 10 mm off it: that gives each haircut its own hairline.
- **Front teeth are mouth**: the two upper ones lie so far forward that they counted as no mouth at all and took the shade of a surface out of doors - two dark blocks behind nearly closed lips. All teeth count as 0.22 deep at least.
- **Patches of light on hair** (2027-01-02; indoors by day a smooth grey-brown area on black hair, beside locks without any). By `VIBE_DEBUG_NEAR_OCC=3` it is the sun's highlight: `people.glsl` STRANDS gives each hair its own lean, but
  those numbers average out from about a metre off and a whole lock lay one way. GLINTS adds wisps that are a pixel or two wide and some forty long at any distance, leaning to the tip and to the side; near program only, gone by a level
  of detail of 3.9. Four noises cost 0.11 ms with 112 people from 3 m, two cost 0.02 (measuring noise 0.03). Faded out from a level of 2 on it did next to nothing: hair seen from 1 m is at 2 - 3 already.
  A noise mixed over two sizes must give the same numbers at a whole step of the distance (no offset between the two), or a seam runs over the head; the haircut's edge had that mistake too.
  Lamps light hair with the sun's scattering now (it had a wall's plain diffuse), and hair asks the sun and the lamps whether they reach the person, never its own head's coarse copy.
- **Eyes in a shaded face** (2027-01-02; A FACE IN THE SHADE in `deferred_lighting.frag`): skin out of the sun took up to 3.7 times the place's light and a warm tint, an eye 1.5 times and the sky's blue as it came: a slate-grey
  white. Now 2.9 times and the same tint. The occlusion of skin in a hollow is never under 0.45 (sunlight that has met the cheek and the nose comes in there, which no occlusion knows).
- **Brows and lashes by a hair's real width** (`people.glsl` `fine_far`, by a pixel's size in metres: 0 at 0.3 mm, 1 at 0.9): lashes are read 2.8 times softer and cover half as much; a brow's hairs differ less in shade and cover 0.40
  instead of 0.54, over the brow painted under them. A brow read softer as well fell apart into crumbs.
- **Cloth lights cloth** (`deferred_lighting.frag`, SKIN LIGHTS SKIN): the cubic for light going round in a hollow for garments too; armpits and folds in the shade keep their colour. The inside of a collar stays near black: every
  ray there meets the body, so the pixel counts as a closed room (`sky_vis` and `open_k` both 0). Lifting it by a share of the open sky was tried and did nothing for that reason.
- Cost of these three with 112 people from 3 m: 13.55 -> 13.59 ms (noise 0.03).
- **Folds where cloth is pushed together** (2027-01-02; `people.glsl people_folds`, near program only): rings round the limb or the trunk, some four centimetres apart, in the crook of the elbow, above the cuff, at the armpit and the
  waist, behind the knee and over the shoe; at elbow and knee as deep as the joint is bent now (`people_bent`, from the palette). How loose a garment sits is measured, not guessed: `tools/character/cloth_loose.py` takes the
  middle distance to the body from `cloth.room` into `assets/people_mh/cloth.loose` (leggings 0, a T-shirt 0.5 - 0.7, a shirt 0.9, linen 1), `player_body.cpp` puts it into the look's row 0. What went wrong first: sleeve and trunk in
  one running number gave a fan of lines from the neck to the armpit (now each its own, the heights blended); a sharp crest looked like folded paper; a number for the left and one for the right drew a line down the middle of the chest.
- **Knitwear** (2027-01-02; sweaters, cropped tops and tank tops looked like clay painted in water colours). Four causes:
  - **Four women read the picture of another cut** (Sanne, Lena, Sofia, Zuri): `make_mh_people.py` leaves the body type out of a garment picture's name, which is right for every garment but the cropped tops, whose two cuts have
    other patterns. Collars, cuffs and seams lay on the steep filler beside the pieces. `kit_fit::own_picture` tells the cut by where its first piece begins and moves the points to a picture that has the pieces there, as a body is
    read; the files stay. All bodies were checked for this (each garment's area on filler, by picture): no others, but for the armholes of the tank tops, whose picture gives no slopes any more.
  - Beside every seam the filler came in through the filtering as well: on knitwear a slope of the picture is never over 0.16.
  - Collars, cuffs and hems had no ribs: `people.glsl people_ribs`, by the strips' places on each picture, some 3 mm a rib; a tank top is ribbed all over (its picture held the ribs a texel wide, which gave streaks).
  - The crumples of worn cloth were as long as wide; now they run along what the cloth hangs on, three times as long as wide.
  - Cost with 112 people from 3 m: the people's drawing pass 1.27 -> 1.31 ms, all of the picture 13.73 -> 13.81 (noise 0.03). The two-centimetre creases stop at a pixel of 1.8 mm, which gave 0.02 of it back.
- **Two haircuts on one head** (2027-01-02: "paper curls"). Marta and Lena were built again in the editor with another haircut and the export kept the old one's files too: the cook joined both, with one strand picture for the two. Every
  strand of the cooked files was found again in the exports (to 0.001 mm), and the wrong haircut's taken out; Lena's own got its own picture back, Marta's far shell its own outline. The cook now stops when it finds two and asks for
  `"groom"` in `game.json`. **To check a cast**: along a long card the strands' place from root to tip (`mh_wardrobe_n.png` a) must rise once; Marta's went round five times.
- **Hair's colour** (`people_hair_tone`): a third of every colour went to grey, against orange locks; dark blond came out olive. Fair hair keeps its own now. Toward a lock's end hairs leave one by one.
- **Shorn heads of fair men** were a grey rubber cap: short hairs take most of the skin's colour now. **Make-up**: the broad dark shade painted round many women's eyes is halved (the lash line stays); the socket's own shade comes on top of it.
- **No lamp shine down in a crease** (`deferred_lighting.frag`, lamps on skin): by the fine occlusion; a floodlight behind the head drew a white line between closed lips.
- Cost of all of it with 112 people from 3 m: 13.71 ms against 13.62 - 13.67 (people's pass 1.14 against 1.12 - 1.14; noise 0.03).
