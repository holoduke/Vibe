# Island upgrade queue

Numbers follow the request. A first pass needs a playthrough before sign-off. Use a separate named build and profile for checks while other sessions are active.

## First pass in the shared tree

| Items | Change | Remaining checks |
| --- | --- | --- |
| 1 | Accumulated NPC injuries and recovery | Seat reactions, co-op sync, respawn and witness response |
| 2, 32, 33 | Dispatch to last report, foot search, sight check before arrest | Check pursuit through alleys and on different storeys |
| 4 | Gulls over inland terrain | Roof clearance and population at different elevations |
| 9, 28 | Arrest typography and hospital return point | Arrest tour and death on foot, in a car and at sea |
| 15, 35 | Closed prison lock, six guard lines, station fleet of ten | Walk and drive approaches, dispatch and returns |
| 16 | 25 passing and 25 conversation subtitles | Voice work and subtitle timing |
| 23 | Staggered stand-up and escape paths into the lobby | Verify seating, path separation and exits in play |
| 29 | Directed reception lights, illuminated ribbed desk, payment terminals, suspended signs, acoustic ceiling and rounded seats | Compare more lighting profiles and staff routines |
| 37 | Low-frequency day and night flyovers when Aircraft is off | Audio and route checks |
| 34 | Pursuit status rings on the map and minimap | Verify loss of sight in solo and co-op |
| 18 | Use action inside race circle | Opponent models and controller playthrough |
| 22, 24 | Five recorded lounge tracks and claret floor | Audition transitions and complete podium and lobby below |
| 36, 56 | Confine cooling-tower steam and use actual previous-frame tree wind | Plumes checked in two views. Assess leaf motion at variable frame rates |
| 12, 58 | Headroom and diagonal camera checks, distant heath tips in far turf | Low ceiling walk and repeated heath comparison at native resolution |
| 59 | Distant clay colour and grass exclusion | Measure GPU times at 60, 80, 145 and 205 m |

## Airport pass

| Items | Implemented | Further checks |
| --- | --- | --- |
| 38 | Regional jet, R1 stand, two groups of four persistent NPC passengers, seat assignments and a shuttle loop to Operations. New arrivals start between 06:00 and 21:00. | Test on a multiplayer client. The two groups exchange at each successful landing. Arrivals walk through Operations to the covered pickup path and return on a later flight. The aircraft is reused and further island travel remains open. |
| 39 | Taxi and base aircraft share runway obstructions. Arrivals queue through final. A late incursion sends the aircraft around again. | Test simultaneous piloted approaches and multiplayer. The taxi test covers an obstruction during descent, a continuous climb, landing, parking and runway release. |
| 40 | Blender exports 171 emitter locations. Runway, approach and taxiway lights have separate lenses and distance-faded glows. | Compare temporal stability in a moving approach at native and upscaled resolutions. |
| 41 | Commuters wait for a usable space before setting off. A covered footpath connects parking with the crossing to Operations. | Check saturation and queues during shift changes in live play. |

## Ground, shopping and racing pass

| Items | Implemented | Further checks |
| --- | --- | --- |
| 3 | Dense forest picks larger forked wood on gentle ground, with darker bark and rounded ends. | Check density and ground contact across seasons. These are decorative. |
| 5, 21 | Walkers leave room to pass, queue behind slower people and check the lobby exit before stepping out. | Stress crowded arrivals at both hotel doors. Priority expires to prevent a permanent queue in narrow spaces. |
| 18, 20 | Race opponents use the physical car seat and steering targets. Opponent wheels now feed the dust and tyre effects. | Verify hand alignment close up and add more track props. |
| 6 | Moved the recovery truck east 2 m and sized the painted bay to fit the bed. The generator checks both ends. | Verified the gap from the western staff row. Stress-test moving deliveries. |
| 8, 57 | Shared soil profile for grass, ground and scattering. CPU reference peak now 6 cm inland. | Compare hummocks, sand, snow and hard objects on steep verges. |
| 11 | The intro hands control back with empty hands. Inventory selection is disabled until Free Roam. | Confirm this interpretation of story mode. |
| 17 | Nearby moving vehicles and pedestrians get space in the grass trail ahead of parked traffic. | Test motion in dense roadside vegetation, including tall shrubs. |
| 27, 44 | Shorter casing contact, three remixed middle distance clips and four passing effects. | Audition with other sounds in a busy scene. |
| 13 | Stopped patrol vehicles now use the same speed rule as civilian cars. | Check multiplayer transfers and service vehicles. |
| 14 | Rescue pickup, camper, lighting rig, cable van and outside broadcast van. Five driveable variants use two base chassis in the west row at the hotel. | Equipment is cosmetic and shares the base collision envelope. |
| 26 | Directional room light replaces the reversed camera view on missed reflection rays. Reject stretched hits. | Check night driving and wet weather. |
| 19 | Two inmates train on mats beside the court. Two bench presses and three shaded benches are installed. | Add a lifting animation with bar contact. |
| 24, 25 | Winter Garden lobby wing with vaulted glazing, concierge, seating and twelve additional people. | Guests are staged outside story scenes. Add routines and working clocks. |
| 30, 31 | BigBarn at Kestrel Court opens 07:00 to 22:00. A rolling shutter allows exit after closing. Reduced room lights, new fruit displays and hours boards. | Check evening staff routines and people already headed to checkout. |
| 45 | Deeper frontal crush moves the load toward the lower rails of the struck car. | Compare pitch and rear tyre lift on a range of vehicle pairs. |

## Remaining work by dependency

1. Recheck interchange exits, crossing turns and barriers, steep slopes and rock stability. Inspect opening blanket, general reveal, castle streaming and stonework, airfield detail, water and lounge lighting.
2. **Ground and vegetation** (3, 7, 8, 17, 56-58). Share ground height for placement and rendering. Check near-field lift, rock contact, fallen forest timber, foliage response, leaf blur and purple grass reach. Compare repeatable routes with the same graphics settings.
3. **People and police** (2, 5, 10, 11, 12, 16, 19, 21, 23, 32-34). Check story handover and ceiling collision. Address avoidance, seating, panic, 50 passing lines, police search and visibility, map indicator, station and prison interiors and yard activities.
4. **Vehicles and dirt track** (6, 13, 14, 18, 20, 45). Check tow deliveries, vehicle access, fitted variants, visible race drivers, opponent dust, track props and collision pitch.
5. **Districts and audio** (24-27, 29-31, 36, 44). Check hotel guest routines, night glass, hospital, supermarket hours and frontage, plant steam and game effects.
6. **Aviation** (37-41). Verify regional flights with multiplayer, extend passenger journeys through the terminal and allow transfers between aircraft.
7. **Review and release** (42, 43). Review changes against upstream and other sessions, run both full suites, smoke-test a staged build and verify distributions before publication.


## Local checks

The patrolback run took unit 103 from its bay in reverse, covering 40.1 m with its original livery. The glassprev and glassnext views use two pairs of camera positions at 23:00. The duplicate frame reflections disappeared in those views. The admission capture led to reducing the reception panel glow. The last glassnext view shows the adjusted panel.

The comparison logs are in build/trshot/heathQA0.log and heathQA1.log. At 1280 by 720 with the reduced test profile, median sum of timed GPU passes across 24 samples per run was 4.77 and 4.78 ms. Plant culling rose from 0.39 to 0.41 ms. The heathfinal repeat measured 4.78 ms across 23 samples with plant culling at 0.40 ms. The view facing Hangar 1 now includes new airport vehicles. Repeat at native resolution before making a performance claim.

The islandqa17 run triggered the first guard recording, loaded all five lounge tracks and launched a forced ambient patrol. The powerqa18 views show steam above the cooling tower rims. The custodyqa17 capture shows the arrest title. The Solstice navigation test checks all sixteen occupants against the packaged hotel navigation mesh. The live test uses the daytime crowd.

## Audio masters

The five daytime tracks in assets/music/solstice_lounge1.ogg through solstice_lounge5.ogg are two-minute instrumental recordings generated with ElevenLabs Music v2 through Higgsfield. In order, the arrangements feature nylon guitar, bossa nova piano, tenor saxophone, muted trumpet and electric guitar with Rhodes. Keep tools/music/solstice.py rehearsal renders separate from these files. The evening band uses the separate solstice_live series.

The gate recordings in assets/voice/prison/gate1.ogg through gate6.ogg use ElevenLabs v4 through Higgsfield. The performance prompts follow the file order.

1. [stern] You're not allowed to enter. Step away from the gate.
2. [firmly] Hold it. This entrance is for prison staff only.
3. [serious] Sorry, you'll need clearance to get inside.
4. [warning] That's far enough. Stay behind the line.
5. [impatient] The gate stays shut. Move along, please.
6. [calmly] Visitors need an appointment. Please turn back.
