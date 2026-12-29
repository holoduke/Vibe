# Traffic and navigation

[Architecture overview](../ARCHITECTURE.md)

## Service station traffic

**Two standstills at the airbase's junction (2026-12-27, evening; one world in thirteen, each half an hour and more).** (1) A car had moved
over for a siren and came to a stand askew behind the corner of a bus that waited to join: it kept its distance to the bus although it
could drive past, the bus waited for it, the police car for both. `npc_traffic.cpp beside_only`: who stands beside or just before a car but
further across is no leader when the car's next metres pass him. (2) A car overtook a queue where the road widens for the junction; the
queue rolled on, a bus joined before it, nose to nose. `can_pass`: no overtaking where `Road::swing` says the lanes lie further out - an
unbroken line. The simulation is the same every time for the same seed: `vibe_server --traffic <days> <seed> near log`, then a print of the one car.

**A player's empty car is PARKED (2026-12-27, evening).** In every rush hour one car stood at the rocket's car park until nobody looked: the
director gave it no ground because "player car 5 is in its way" - which stood neatly in the next bay. A player's car carried `kVsPhysical` only,
never `kVsParked`: nobody could tell it from one that is about to drive off. `vehicle_space_world.cpp` says it now (nobody at the wheel, it
stands), and what was written for parked cars works for it: the 4 cm of the guard, `site_drive.cpp parked_by`, the way round an abandoned car.
What the commuters lacked besides: a bay with a player's car in it is not free (`players_near`), and who finds his taken takes the next one
along the aisle, else another, else drives home (`another_bay`; half way in he backs off first). Test: `[baypick]`, eight players' cars that
change bays every two minutes.

**The lights count who has crossed his line (same evening).** `TcJunction::box` was everybody within `box_r` (14 m) of the middle; the stop line
can lie 20 m from it. One who came over on amber was in neither count, the refuse lorry of the side road got green, and the two stood nose to
nose at the shopping centre: 54 cars waited long in that rush hour. `traffic_centre.cpp measure` counts the piece between.

The coast road station used to double as a commuter garage. Its arrivals stopped in the public aisle until they were out of sight, or for 25 seconds with another arrival behind them. The [island setup](../../src/engine/island_traffic.cpp) now directs those residents to Shoreside. The original slot and lane numbers preserve existing saves. [Commuters](../../src/npc/commute.cpp) change destination after initial placement and when restoring a legacy journey. A car already at the end of the aisle takes the exit from its current position.

[Station visitors](../../src/npc/npc_traffic.cpp) check reservations and the vehicle footprint at each candidate space. The approach begins about 90 m out. A car with nowhere to stop stays in its lane. At the turn it [checks again](../../src/npc/npc_step.cpp) and releases the reservation if another vehicle has taken the space. The next opportunity is on the next lap.

When a distant car starts receiving more frequent updates, [displayed motion](../../src/npc/car_show.h) keeps the acceleration limit for the next second to smooth out any remaining prediction error. Braking and collision checks still take effect immediately.

## Social choices

The [town simulation](../../src/npc/npc_town.cpp) uses on-foot player
positions and velocities for personal greetings. A standing resident
notices a slow approach within 2.8 metres on the same floor. The player
must be in front unless they are already inside the resident's personal
space. Outgoing people respond sooner. A sight check at head height
uses the town's existing search budget when navigation is available.
Nearby residents give one another time to respond. They turn toward the
visitor they noticed, even when a different player is watching.

The site loader remembers which group and coffee spots are neighbours.
When deciding where to stand, people prefer companions, remembered
friends, coworkers and people with a shared interest. An unresolved
dispute makes that group less attractive. Once nearby, the pair weigh
both people's energy, caution, familiarity and unfinished business.

[Conversation timing](../../src/npc/social_choices.h) is chosen once per
exchange. Confidence and sociability influence who speaks first.
Aggression matters during a dispute and empathy during an apology.
Familiar people leave a shorter pause. The listener's nod follows the
current turn. Both people use the same pair of dialogue lines and each
has their own cooldown. The decisions use the town's existing traits
and saved relationships. A visit and its timing are transient.

The [local listener](../../src/engine/vk_engine/ui/encounters.h) starts an
exchange during the first 1.25 seconds of the opening. The answer must
belong to the same two residents and match the original line. A missed
answer frees the channel 5.5 seconds after the opening. Use `[encounters]`
to check interrupted exchanges and reassigned view slots.

The [dialogue selector](../../src/engine/vk_engine/ui/encounters.h)
lets a passing remark finish before a nearby greeting or exchange can
start. During the pause between ambient remarks it only accepts
openings and greetings in their first 1.25 seconds. The original
listener has the next turn even when someone else comes closer.

The `town` tests cover interrupted approaches, group preferences,
blocked sight and both speaker orders on the shopping centre map.
The `encounters` tests cover voice priority and reply timing.

## Residents, shifts and driving decisions

The [town clock](../../src/npc/town.cpp) supplies the same sleep and return times to background sweeps and detailed plans. [Daily decisions](../../src/npc/daily_life.cpp) give care and work priority over leisure. An empty pantry, cash on hand, missed meals, stress and fatigue influence shopping, meals and rest. Occupied service posts count as employment. The post itself still follows its site's operating rules.

[Visitors](../../src/npc/npc_people.cpp) choose from the activities available where they are. Photographers favour viewpoints and can carry cameras. Other interests bias walks, quiet spots or group activities. Shoreside residents use their own porches and beds. In the residential world, visitors without an accessible home retire and return out of sight. Chat eligibility is separate from identity, so a sleeping person retains their address.

Shared interests pair residents when the population is created or the authored profiles change. [Conversation](../../src/npc/npc_town.cpp) and visits also use remembered friends, colleagues, arguments and care commitments. At a doorstep both residents catch up to the current minute before recording the visit. Each remembers the other and gets a break before another call. The existing town save stores those memories. Hobby pairs and work assignments are derived again on load.

[Commuters](../../src/npc/commute.cpp) on the residential map use staggered shifts for departures, pay and time off. The garage representing home is reversed for tower tenants. A shift change staggers departures without interrupting a journey. Couriers can make multiple deliveries on duty. [Highway and commuter drivers](../../src/npc/traffic_follow.h) allow more following time in rain, darkness and after stressful events. This leaves manoeuvring speeds up to 6 m/s and the stationary clearance unchanged. Near and distant simulation use the same adjusted cruising speed. During a turn, an angled car's length contributes to its width across the road. Opposing traffic gets an extra 30 cm of lateral clearance, including while both cars are briefly stopped.

The `[town]` simulations cover sleep and wake-up, time jumps, shift pay, visits, saved relationships and a population of 100,000. The `[commute]` and `[drivingai]` simulations exercise traffic, parking and following distance.

## Emergency vehicles beside a wreck

A [routed car](../../src/npc/npc_traffic.cpp) can be alongside a disabled vehicle while its planned return to the lane still crosses the obstruction. At low speed it can hold its heading at up to 2 m/s until the rear clears. The [clearance check](../../src/npc/queue_reroute.h) starts from its actual position, looks six metres ahead, includes moving traffic and rejects bends that would take it off course. The normal movement guard still checks every step.

If the [ambulance planner](../../src/npc/medic.cpp) cannot find a first move past a stopped vehicle, the crew can reverse up to four metres over the route just driven. They check the rear path first and wait for a fresh plan at the new position. This works en route to a call and on the drive home. The patient and assignment stay with the same crew.

The regression cases in `[reroute]` and `[medic]` cover the Shoreside exit geometry, oncoming traffic, pedestrians, a blocked reverse and a single available planning grid per tick. Use `VIBE_LOG_PLAN=1` and `VIBE_LOG_MEDIC=1` to follow the recovery.

## Blocked zebra crossings

The [crossing controller](../../src/npc/crossing.cpp) keeps a stop line down as a driver brakes. If a stranded car covers the usual line, the controller tries to hold the queue farther back, provided the next car has room to brake. A pedestrian needs a real gap when a stop line cannot be placed.

After the existing eight-second wait, [bus passengers](../../src/npc/zebra_walk.h) can steer around a stopped vehicle and rejoin their route. They check the space swept by each step and keep their lane protected while passing outside the stripes. At the island they ask for the next half separately. Signal and zebra stop lines apply to drivers. A physical gate still blocks people.

A moving responder closes the crossing to new walkers. People already crossing retain protection. At a junction a stationary siren can request priority for six seconds, giving the driver time to start on green. After that the other phases can run. The crossing tests use the coastal bus stop dimensions, a stopped car with and without a siren, and a queue on each side.

## Police car recall

When dispatch releases a unit or its scene ends, the car waits for its assigned officer. The five-minute timer starts on recall (`call == 3`) and uses simulation time. An active scene can last longer. Repeated release orders leave the timer running.

[Road traffic](../../src/npc/npc_traffic.cpp) uses the same rule for highway and side-road patrols. If the walk back or the entry animation stalls for five minutes, the game clears the officer's interrupted action and seats that same officer in the stopped car. The lights turn off and the unit resumes its route. A dead officer or an abandoned car stays under the normal recovery rules.

The `[recall]` tests exercise a blocked door, a second dispatch, a long scene and the drive back to the station.

## Gunfire near workplaces

The crowd handles shots separately from nearby crashes or falls. A shot within 85 metres that would normally make someone duck can interrupt their job, conversation or wait at the kerb and send them running. Distant shots still use the existing hearing and fatigue rules. Renewed gunfire lets people keep good cover.

When a work spot has no safe outgoing link, the escape planner checks the site's navigation mesh for a clear run across the yard or along a wall. It checks the whole segment and shares a limit of 192 candidate checks per simulation step. A blocked worker can request a path through an aisle. The crowd checks the returned corners against the shooter's position and exclusion zones. Fleeing civilians keep their usual steering and vehicle avoidance.

To reproduce the depot scene, stand at (1535, 54, 2025) facing east with `VIBE_TEST_FIRE=1` and `VIBE_LOG_CROWD=1`. The `[npc][crowd]` tests exercise the depot's actual work spots with an open yard and with a simulated aisle detour, a crash followed by a shot and sustained gunfire.

## Incident recovery

[Recovery rules](../../src/npc/recovery.h) track short reversals and failed replans inside a 10 m radius. A successful departure resets the clock. The traffic and commuter simulations share a limit of one background recovery within 40 m every 15 seconds. The observation clocks restart on load.

- Drivers still try detours, passing, reversing and parking. An ordinary car that stays in the area and comes to a stop can be recycled off screen after 105 seconds, or 210 seconds behind another car. The faster existing exits for blocked cars, parking aisles and stopped commuters use the same local limit. The regular traffic fallback skips police, buses, emergency calls and player vehicles.
- [Roadside wrecks](../../src/npc/tow_rule.h) wait for the recovery truck. Background collection requires a settled car, ten seconds out of view, and no recovery truck within 35 m. Beyond 400 m the usual wait is 60 seconds for commuters and 120 for ordinary traffic. Closer wrecks get three minutes for a truck. The protected radius shrinks from 90 m to 35 m after 15 minutes. A player looking at the wreck within 400 m keeps it on scene.
- [Ambulances](../../src/npc/medic.cpp) can hand a call to another unit once after two minutes without progress. A blocked return needs an unseen, empty bay. A crew checks the ground around a casualty before giving up at a drop. Losing contact or closing an unreachable case never reports a pickup.
- [Fallen bodies](../../src/engine/vk_engine/people/ragdoll.cpp) stay during a recoverable fall or a reserved medical response. After ten seconds out of view, ordinary bodies can clear after two minutes beyond 95 m or four minutes between 35 and 95 m. Submerged, pinned and out-of-world bodies can clear after 45 seconds. Removal releases the medical call and obstacle.

Run the `recovery`, `tow`, `jam`, `traffic`, `commute`, `car_show`, `medic`, `ragdoll` and `live` tests together. For a live roadside check use `VIBE_TEST_CAR_KILL=85` with `VIBE_LOG_WORKS=1` and `VIBE_LOG_JAM=1`.

## Traffic around a roadside recovery

[VehicleSpace](../../src/npc/vehicle_space.cpp) gives moving responders priority over stationary beacons. A driver stays on the shoulder until the rear of the responder clears the driver's bumper. Vehicles on a separate level of a flyover are excluded.

[Commuters](../../src/npc/commute.cpp) check their actual position before stopping on the shoulder. A car already crossing a junction continues across. When a moving responder approaches, commuters defer new passes and release any reserved passage for a pass they have yet to start. A driver already steering around an obstacle completes the manoeuvre.

[Quarry trucks](../../src/npc/quarry.cpp) slow down before steering around a parked vehicle on an open road. They check the width of the obstruction and the available pavement. Before entering the opposing lane, the driver checks for approaching traffic along the road around the bend and allows time for the slow swing out. Close clearance checks use the sides of the vehicles when the gap between their bounding circles is too small to decide. They wait behind a live queue and on narrow roads.

[Recovery trucks](../../src/npc/works.cpp) check the gap between two queues that have pulled over. A red light, a gate or a pedestrian cannot trigger a pass. If both lanes are blocked at the wreck, the truck brakes early to leave room to turn and reverse up to it. It waits while another vehicle occupies the loading area.

The [game](../../src/engine/vk_engine/people/works_world.cpp) and [server](../../src/server/server.cpp) give drivers the same outline used by the collision check. The outline grows from 8.8 m to 9.8 m as the deck slides out. During a three-point turn, following drivers keep the start of the turn clear until the truck begins its final reverse or finishes turning with the load. The driver can shorten the last forward leg once the deck points at the wreck. A loaded truck keeps priority for the first 75 m around the wreck while merging back into traffic.

The `[drivingai]` tests exercise these decisions. The `[tow]` tests also cover the route to [Westvale Auto Salvage](places.md#westvale-auto-salvage).

## Driver decisions in traffic and races

[Highway drivers](../../src/npc/npc_traffic.cpp) and [commuters](../../src/npc/commute.cpp) look for vehicles moving into their path. The [merge check](../../src/npc/traffic_follow.h) compares the time a vehicle will occupy the lane with the time it will take the two cars to pass each other. It looks up to 1.6 seconds ahead for lane entry. Highway drivers can also see a nearby driver's intended return from a pass. Commuters use the direction of their route at the other car, so a curve does not count as a lane change.

The following distance grows with the leader's speed and the driver's preferred time gap. At a stop, highway drivers leave eight metres for manoeuvring and commuters leave three. A fast approach adds up to four metres of braking room. These adjustments happen before the vehicle collision check.

[Race drivers](../../src/game/race.h) use the [projected width and velocity](../../src/game/race_cars.h) of each rival, including cars spinning across the track. They look ahead by braking distance and check both passing lanes for approaching traffic. A driver holds position in a blocked queue and checks behind before reversing out of trouble. Drivers approaching the narrow route around a dirt jump make room to merge.

Run `bash tools/dev/bld.sh --tests=drivingai` for the focused checks. The Northbank simulation approaches a wreck at 44 m/s and measures clearance with and without a passing lane. The longer `[traffic]` and `[race]` runs include the half-hour traffic simulation and a four-car, three-lap dirt race.

## Detours around stopped vehicles

[Traffic](../../src/npc/npc_traffic.cpp) checks the lane in the shared vehicle space after a sustained stop. The first check is staggered by driver patience, with a base wait of 14 seconds. A failed search can retry every eight seconds. Cars can detect an obstruction even when it only appears in the collision guard. Pedestrians, stop lines, road hazards and cones retain their own rules.

An ordinary cruising car asks the road graph for a way past the stopped vehicle that rejoins the course up to 400 m ahead. The path must start in front of the car and use a connecting road. It follows the right-hand lane with the normal collision guard, then resumes cruising on the course. A second obstruction can trigger another search on the detour. If no forward turn-off is reachable, the driver at the front can try a short local manoeuvre or turn around when safe. A temporary obstruction never closes a road for everyone. Buses retain their scheduled routes and emergency calls retain their own routing.

[Commuters](../../src/npc/commute.cpp) now decide after identifying the current obstruction. A stationary external vehicle can be the head of the queue even when there are no other commuters ahead. The search excludes its position and starts at the driver's progress between path samples. A route change preserves the current vehicle pose. At a junction, a driver waiting for ten seconds continues to yield to moving sirens and checks the physical conflict lanes even when a nearby siren has stopped.

The `[trafficjamfix]` simulations cover a blocked road, three drivers in sequence, a vehicle detected only by the guard, an ambulance ahead of a commuter, a short stop and a signal. The `[vehicle_space]` tests check that a stationary siren cannot hide a moving one.

## Escapes and evasive steps

A frightened civilian weighs the first turn and the hiding place together. [Escape planning](../../src/npc/escape_plan.h) searches up to 256 reachable nodes within 92 metres of travel, penalises approaches to danger and discounts routes and destinations already chosen by nearby people. [Crowd movement](../../src/npc/npc_crowd.cpp) samples both flanks on open ground. Bus passengers can leave along the front of the shelter and round either end of the glass, even inside the highway buffer used for hikers. A blocked runner tries a different branch after one second.

The authority checks the line from a crouching head to the danger against static geometry. Walkers share the result for a given node and threat during a step. Each route can use up to six new checks from the shared budget of 48 for hearing and cover. If the danger persists behind a wall, a person already crouched can stay there. A safe route or a clear line out may be unavailable.

[Vehicle approach](../../src/engine/vk_engine/car_hits.cpp) predicts contact along the actual direction of travel. For a driven vehicle, [the evasive step](../../src/game/traffic_step.h) uses the warning time to plan a weight shift, checks both sides when the nearer exit is blocked, then brakes at the landing. The host and single-player renderer interpolate the pose and [fit the knees and arms](../../src/anim/injury_layer.cpp) over the current stride. Network peers receive the existing locomotion and mood stream. The short vehicle reaction has no dedicated network message.

The `[crowd]`, `[pedestrian]` and `[hit]` tests exercise route choice, shelter, highway stops and both blocked and open exits. The animation suite checks planted ankles, joint lengths and both directions of the manoeuvre.

## Pedestrians around vehicles

Paths and free escapes now use `World::Impl::walk_toward` for acceleration, foot speed, crowd separation, turning and pose transitions. A free escape still chooses its destination from the terrain and checks the ground height after the step. The motion matcher predicts the new turn from the runner's movement and directs the gaze through the bend.

[Foot traffic](../../src/npc/foot_traffic.h) takes oriented vehicle outlines from the shared [vehicle space](../../src/npc/vehicle_space.h). One nearby query supplies the corner choices and the swept stride check. Approach tests use relative velocity, reject blocked land and discourage switching sides. The final stride measures forward progress after separation. A runner slows down or plants their feet when blocked.

The vehicle guard shares the two relative axis projections across its four separating axes. [Vehicle tests](../../tests/test_vehicle_space.cpp) compare the result with the four-axis reference over 4,096 pairs and measure both paths. They also exercise the approach and departure around angled cars, terrain exclusions and closing traffic.

## Passing a stationary player

On open stretches of road, highway traffic and commuters use [WalkerPass](../../src/npc/walker_pass.h)
to plan a path around a player who has stood still for at least 0.6 seconds. A moving player or a
late crossing keeps the normal braking rule. The driver checks the full path out and back against
roadside obstacles and traffic, including seven seconds of projected motion. If the way is blocked,
the driver leaves room to start again.

The steering target follows a curve measured in metres along the lane. Its slope and curvature
reach zero at both ends. The driver holds the offset until the rear bumper is two metres past
the player, then returns over 21 metres. The car still steers on its wheels. The shared collision
check runs on every move. Buses, long trucks, parking manoeuvres and emergency calls keep their own rules.

Run `bash tools/dev/bld.sh --tests=walkerpass` for clearance, turn rate, crossing, oncoming
traffic, a blocked lane and a commuter on a bend.

## Westvale waste collection

| Westvale departure (game time) | Stops | Bins |
| --- | --- | --- |
| 06:00, 10:00, 14:00 | Mall west entrance, south car park, works depot | 6 |
| 07:00, 11:00, 15:00 | Works depot, then the residential loop in Shoreside | 10 |

The collection service uses the quarry fleet's road graph and chassis pool. `npc/collection.h` joins
the right-hand lanes between gates to the drives inside each site. A run starts on the game clock.
Traffic and collection stops take simulation time. A late truck skips a departure if it is still busy.
Loading a game partway through a round places each truck on the timetable. The host sends two
elapsed times at the end of the quarry message. Both machines reconstruct bin fill and joint motion
from the same route. Empty bins refill on the next round.

`npc/collection_rig.h` positions the lift from the posed truck and lands the bin at its original curb
height. The load comes out at the western bulk bays. Run `blender -b --python-exit-code 1 --python tools/recycling/make_collection.py`
to rebuild `levels/city/places/recycling/collection.mesh`. The joint names are shared with `collection_draw.inl`.
Run `bash tools/dev/bld.sh --tests=collection` after moving a stop or changing the roads.
`VIBE_LOG_QUARRY=1` prints each stop's position and expected seconds from departure.

## Blocked overtakes

[Highway traffic](../../src/npc/npc_traffic.cpp) leaves a gap behind a stationary obstacle while a driver is passing. If an approaching patrol stops, the passing driver still treats it as a conflict. After 2.5 seconds without making two metres of progress, a stopped driver can request a local route. A driver starting from the shoulder gets five seconds to steer out.

The [manoeuvre planner](../../src/npc/manoeuvre.h) checks vehicle outlines, people and terrain. It looks for a clear return to the driver's lane or shoulder, including a reverse move into the gap. If the driver cannot get back in, the oncoming driver can try its own side of the road. They share the local turn token. A plan stalled for eight seconds releases the token so another driver can try. The [car update](../../src/npc/npc_step.cpp) keeps the normal collision guard and retries without marking the road closed.

Run `bash tools/dev/bld.sh --tests=passjam` for the late patrol, reverse, siren, blocked return and delayed shoulder opening scenarios in [test_npc.cpp](../../tests/test_npc.cpp).

## South Highway fire and rescue

The watch deck and roof plant are present at both viewing distances. The close model adds open turnout lockers, extraction reels, roller guides, the service ladder cage and dispatch equipment. Daylight room lighting reaches into the bays. The existing collision slab and two departure paths stay clear.

The six-wheel tender uses [the Blender vehicle generator](../../tools/airfield/make_vehicles.py). Run it with `-- --crash-only --blend build/trshot/rescue03.blend` to rebuild only this truck and save an editable copy with separate wheels and steering. The pump outlets, roof equipment, cab trim and lighting use the existing material groups. The [response planner](../../src/npc/fire_response.h) and the drivable vehicle share the original wheelbase and body dimensions.

The [fire station](../../levels/city/places/fire_station/place.pkg) is a streamed two-bay building at (1551.133, 65.90, 1827.129). The west apron meets the south highway via `fire_station/access`. Rebuild both levels and the collision sidecar with `tools/fire_station/make_station.py` in Blender. The concrete slab has an open driving pad at deck height for pedestrians and NPC vehicles. Its existing box supports physics bodies. The crew shares the emergency service's road graph and the NPC vehicle space.

[FireService](../../src/npc/fire_response.h) ranks reachable calls by urgency and distance. Each engine reserves one incident and carries 4,300 litres. It slows before turns, checks its swept path for stopped vehicles, and checks its body against traffic and people before moving. It returns and backs into its own bay after a call. The game scans vehicle damage and persistent ground fires five times per second. A truck needs a road within 39 metres of a fire and a clear arc for its monitor.

[Fire engines in traffic](../../src/npc/fire_response.cpp) check the next 92 metres of the route, including bends. When a vehicle stays below 0.8 m/s, the truck asks the [road graph](../../src/npc/road_graph.cpp) for a route around it before the next junction. The obstruction applies to that search alone. A route must start ahead, respect one-way roads and add at most 180 metres.

On a straight road the truck can keep moving if the entire lane change is clear. Otherwise it brakes to leave 12 metres of steering room. The [manoeuvre planner](../../src/npc/manoeuvre.h) uses the truck's 5.45 m wheelbase, body outline, nearby traffic and terrain to find a way past on either side. It can reverse when already close. The truck checks each move against the live vehicle space and waits if the passage closes. Near the fire it can pull alongside a stopped car and start pumping. Run `bash tools/dev/bld.sh --tests=fire` for the close stop, blocked lane, barriers, cancelled call, short approach and one-way bypass cases.

The monitor solves the launch velocity for gravity and linear drag relative to the wind. Water travels as 60 volume parcels per second at 32 litres per second. A static obstacle intercepts the stream before it can cool the target. Spray visuals only run near the camera. The first impact on a burning vehicle moves its fire to the point on the die-down curve that matches its current brightness. Subsequent water shortens that stage. This prevents a smouldering engine from igniting or an engine fire from spreading into the cabin while the water hits it. The service runs on the authoritative machine with the ambulance simulation. Its vehicles have local views and no dedicated network snapshots yet.

## People and cars that live their own life: the NPC engine (2026-11-24)

**`src/npc/npc.h`, `npc.cpp`** - in `vibe_core`, no Vulkan, physics or network in it. Up to 100 agents (`kMaxAgents`), fixed steps of 0.1 s, a seeded generator: the same seed and number of steps give the same world. It is given
- a **site**: a text file of nodes and links (where one walks), seats, spots (till, stove, shelves, pumps), bays, pump stops and car paths. The station's is `levels/city/places/service_station/gasstation.nav`, written by `nav()` in make_gasstation.py - change the model and the life follows;
- a **road**: a closed course as a function from metres to a point and a direction.

Who lives there: a cashier, two cooks and a server at their places; 14 locals who sit (booths, stools, tables, the benches outside), look at the shelves and wander; 26 cars round the course, half each way, on their right-hand lane, keeping behind the car in front. The cars that pass the station on their side carry one to three people; 38 % of them pull in - to a pump (the driver fills up, may shop and pay) or to a bay (they eat) - wait for their people and drive on. Five cars stand parked. A car that stood 20 s on the site behind another goes anyway: nothing may stand for good.

**Shown by the engine** (`vk_engine/npc_world.cpp`; shooting them, their network events and the blood: `vk_engine/people/npc_hits.cpp`; the cars in jeep.cpp `npc_cars_init` / `npc_cars_place`):
- People: the soldier's mesh and animator, as other players are drawn (`MpAvatar`, `unarmed`), sitting with the animator's seat pose. The nearest 28 within 150 m (a frame can skin 48 bodies in all). There is one body mesh: everybody is a soldier until there are civilians.
- Cars: 15 cars without physics (copies of the sports car, saloon and pickup: the same meshes), lent each frame to the NPC cars within 700 m, nearest first; paint from the agent's `look`. Wheels roll and steer, brake lights, head lights in the dark. A walker collides with them; they do not collide with a driven car and cannot be entered.
- Only in home's chart.

**Multiplayer** (protocol 5, `kMsgNpc`): the host steps the world and sends it four times a second (`serialize()`: 4 + 18 bytes an agent, unreliable); a client `apply()`s it and only blends between the last two states. A client that becomes host starts the world anew from the seed (one jump).

**The bus always goes on (2026-12-01; `npc.cpp` "A BUS ALWAYS GOES ON", `bus_speed` / `bus_depart`).** Owner: three buses stood at a stop for good, the traffic behind them too. Cause: a bus stood its 20 s and then a second more for as long as anybody was on his way to its door or on the step - unbounded; boarders all make for one point by the door and had to come within 0.25 m of it while `keep_apart` held them a body's width apart, so some circled it for good; the buses behind queued in the lane short of the stop (they only open at the stop) and the cars behind counted the standing bus as a car in the queue (`queued`) and never went round. Now: a bus stands `kBusDwell` (20 s), more only while somebody is on the step, never over `kBusDwellMax` (35 s) - then who is still walking to the door stays behind (back to the stop), who is on the step is put in his seat or out by the door; nobody starts for the door in its last 12 s; "at the door" is within 0.9 m; a bus held short of its stop for `kBusHeldStop` (6 s, within 40 m) opens its doors where it stands; a bus standing at a stop is not `queued` (the traffic goes round it); a bus stood elsewhere for `kBusStuck` (40 s, 90 s if a player is within 120 m) drives on through what holds it at 3 m/s for 6 s, as the commuters' cars do; a commuter shot while he had a seat gives it back. `VIBE_LOG_BUS=1` now also logs every 600 frames a line a bus (s, way, speed, stop it stands at, time left, time stood, seats taken, the car in front and the gap, and every commuter it waits for with his state and distance to the door) and the counts of people left behind / buses driven on.

Tests: `tests/test_npc.cpp` (half an hour stays sane, same seed same world, every car leaves again, the wire, taking over; 2026-11-27: four of them failed because `World::serialize` no longer wrote the agent count - `out[3] = ...` had ended up inside the comment after the format byte, so every state message said 0 agents and `apply` refused it: no LAN replica of the station's people. Fixed in `npc.cpp`; 132 / 132 test cases pass). Hooks: `VIBE_LOG_NPC=1` (census and what each car at the site does, every 300 frames), `VIBE_NPC_FAST=<n>` (n times as fast), `VIBE_NO_NPC=1`.

Measured (1280 x 536, in the diner, 18 people posed): CPU frame 3.14 -> 3.28 ms; GPU passes unchanged. Two instances on one PC: the client's counts follow the host's.

Found on the way: a car that reserved a lane's far pump while another stood at the near one never got there, and the near one waited for the far one - both stood for good. Now the far stop is only taken while the near one is free.

Not done / not checked: people are not solid and do not avoid each other or the player; nobody opens a car door or is seen inside a car; cars do not react to a player's car on the road; a still picture cannot show flicker - the fixes above are in the model but were not watched in motion; night.

## NPC cars drive like cars; people in them; the edge that stopped a walker (2026-11-25)

- **How a car moves** (`npc.cpp`, "HOW A CAR MOVES"). It was a point slid along its line with the nose eased round: where the way in left the lane it jumped two metres sideways, it turned on the spot, and south of the mouth it drove out through the air. Now it is a bicycle model: a rear axle, a 2.7 m wheelbase, front wheels that steer (0.6 rad at most, 1.5 rad/s), speed that changes by 1.8 m/s2 up and 3.2 down, and no faster through a bend than 2.6 m/s2 sideways. It steers at a point of its line ahead of it (pure pursuit) - on the road the line is its lane, on the site the nav file's paths - and is never put anywhere: it drives from the lane into the station, out of a bay backwards on an arc, and out on to the road, where it waits for a gap. `s` along the road is the place on the lane beside the car (so the inside of a bend is shorter).
- **What the body does** (jeep.cpp `npc_cars_place`): it lies on the slope, leans out of a bend, squats under power, dips under the brakes; the wheels stay on the ground and point where the turn says. This is a model of how a car moves, not the rigid-body simulation the player's car has: there is one simulated vehicle in the physics world. NPC cars do not collide with a driven car.
- **People in the cars**: a hidden person's `View` says which car and seat (`car`, `seat`; the wire is 19 bytes an agent, format 2). The driver and whoever sits beside him are posed in the shown car's seats (`npc_car_seat`), hands on the wheel. A moving car with nobody of the engine's at its wheel gets a driver all the same. Within 90 m. Seen through the glass they are dark figures: they sit in the roof's shadow behind tinted glass.
- **The ways' heights** (make_gasstation.py `onroad`): the ground east of the plot as the engine makes it, not clamped at the terrace's level.
- **The edge that stopped a walker**: the forecourt's collision slab had its top exactly at the ground, and its east face stopped a player walking in from the road at x 1642.3 (by the drain cover). The slab's top is now 4 cm under the ground; the level ground itself is walked on. Rule: a collider's top that is meant to be flush with the terrain goes under it.
- Tests: "a car only ever drives" (40 minutes step by step: no step longer than its speed allows, no turn over 0.09 rad a step, under 12 cm sideways). Hooks: `VIBE_NPC_WARM=<s>` (so much of their life has passed at start; with `VIBE_LOG_NPC` the moments a car turns in are logged), `VIBE_NPC_NO_RIDERS=1`, `build/trshot/walk.sh` (walks the player forward from a place and prints where it got).
- Looked at: four moments of a pickup turning in, a close view, with and without riders; 20x for 30 minutes of their time on the real site (cars stop within 0.4 m of a pump's mark and 0.1 m of a bay's, all leave again). Not looked at in motion on screen - stills and numbers only; night.

## Nobody walks through anything; car doors (2026-11-26)

- **NPCs and obstacles** (`npc.cpp`, "NOBODY WALKS THROUGH ANYTHING"). A walker *steers*: whoever or whatever is close and in the way pushes its heading away and round - people pass on the right, a car is gone round by the side nearer the walker's target (`steer_clear`). And it *cannot*: after every step it is put outside every car's outline (2.04 x 4.7 m, plus a body's 0.34 m) and 0.54 m from everybody else (`keep_apart`). Its own car is not in its way. A place it cannot reach (somebody on it, a car over it) is given up after 4 s without getting nearer. A car on the site waits for somebody on foot within 8 m ahead of it (its own people excepted; after 20 s it goes, as before). Test: over 40 minutes no walker is ever inside a standing car's outline or nearer than 0.30 m to another person.
- **Doors** (`jeep.cpp`, "THE FRONT DOORS open"). The car models have no doors - a body is one skin with the gaps drawn on it. At load the two front doors are cut out of `body.mesh`: every triangle whose middle lies in the door's box (beside the front seat, sill to roof, from 1.05 m ahead of the seat to 0.5 m behind) is the door's - skin, glass, mirror, trim. Each turns 64 degrees on a hinge down its front edge; open or shut in under half a second. Shut, nothing shows (the same triangles in the same place); open, the cut follows the triangles' edges, not a drawn gap. Not the jeep (open-sided). `VIBE_NO_CAR_DOORS=1`: none.
  - An NPC's door is open while it gets in or out (`npc_cars_place`: its `Act` and seat), shut again for the last half second.
  - The player's: the driver's door stands open for a second when getting in or out (the getting in itself is still instant).
- Seen: a driver getting out at a pump, five moments - shut, open, open, open, shut. Not seen: the player's own door; a passenger's door; people going round a car (the test holds the rule, no capture was made).

## Power station and Northbank commuters

The [coastal routes](../../src/engine/north_commute.h) add 18 power station employees and 26 circuit employees to the original 250 drivers. Both groups drive the power station access road. The circuit team turns off before the station. Staff use the normal traffic rules at both junctions, including giving way to oncoming traffic on a left turn.

At the power station drivers circle the forecourt lamps, park outside the restricted area and walk to reception through the gap between the rows. At Northbank they use the public loop, park in rows B and C and walk through checkpoint 02 to the timing building. The [parking system](../../src/engine/vk_engine/places/residential.cpp) keeps the 12 station spaces and 24 circuit spaces available for live traffic. A driver waits at home if every suitable bay is reserved.

The new lanes, bays and workers follow the old entries so a previously saved journey keeps its indices. The [round trip test](../../tests/test_signal_plan.cpp) loads the old layout and follows employees on the baked roads, into their bays, on foot to both buildings and back home.

## The commuters: cars that drive to the tower, park, and go in (2026-12-01)

`npc::World` owns the [commuters](../../src/npc/commute.cpp) and calls `set_commute` before `populate`. The default is 294 drivers when both coastal destinations are available. `VIBE_COMMUTERS=<n>` sets the total up to 300. `VIBE_NO_COMMUTE=1` disables the system. Drivers travel between home and a reserved bay, get out, walk to the building and later retrace the walk and drive home. Stay lengths depend on the time of day and destination.
- **The roads are a graph of one-way lanes** (`npc::CommuteSetup`, built in `vk_engine/npc_world.cpp`
  `commute_setup`): the course's two directions (from the NPC world's road), the south highway's two lanes, the four
  ramps (in their driving order: R4 and R3 are stored against it), the tower road and its T junction (in: a right turn;
  out: a left turn across the southbound lane), the car park (in at the gate, north up the east aisle, along the north
  end, down five aisles, out along the south end), the airfield's road and its mouth, the station's site paths
  (`site:inpark+aisle`, `site:outpark`). Where a lane leaves or joins another is found from its ends (within 9 m,
  the same way; a lane change blended in over 35 m); where a `minor` lane meets or crosses another lane is found from
  the geometry (2.2 m, and within 2.5 m in height: a flyover crosses nothing). The log lists every lane, what it leaves
  and joins, and where it gives way.
- **Navigation up front**: when a commuter gets its task (to work, home) Dijkstra over the junctions plans the whole
  route, which becomes one path with the speed allowed at every point (the lane's, the bends', a stop at the end) and
  the places where it gives way. Then it drives that path.
- **Driving**: whatever is on its path ahead (commuters, the world's cars, players' cars, players on foot) it follows
  at a time gap; of two cars each on the other's path the one nearer goes first; at a place to give way it goes only
  into a gap of 3 s (commuters on that lane, and the world's traffic on the course). Within 400 m of a player a car is
  the bicycle model with pure pursuit (as the world's traffic), beyond it is moved along its path (no steering). The
  world's traffic sees commuters on the course as its own cars (`build_things`); the station's own cars wait for them
  on the site. Nothing stands for good: stood 40 s unseen (90 s seen) where it should drive, it drives on (logged "stuck").
- **Two jams found and removed (2026-12-01, the owner: "still huge traffic jams ... a van driving through cars")**, both by a 25-minute run at `VIBE_NPC_FAST=10` with `VIBE_LOG_COMMUTE=1` and the eye held at the place. (1) THE TOWER'S CAR PARK: `park-out` began a metre BEHIND where `aisle-1` ends; a car's place along its route only walked forward (`step_drive`, "how far along"), so at that step back every car out of aisle-1 lost its route, drove on off it and stood - the park filled behind it and each car, "stuck" after 40 / 90 s, drove on THROUGH the others (the ghost rule): 123 stuck and 47 off the path, then 0 and 0. The lane now begins at the aisle's end (`npc_world.cpp commute_setup`), and the walk also takes the nearest point within the next 5 m. (2) THE GARAGES: a car come home left the world only with no player within 160 m (`kWatch`), so with a player anywhere at the service station they stood at the end of the way in and queued. Now `seen()`: a player within 160 m who is within 14 m or looks that way within 75 degrees (`World::set_eye_dirs` / `Commute::set_eye_dirs`, from `npc_world.cpp`); a car looked at stands 25 s at most once another has come up behind it. Leaving home asks `seen()` too. Not done: the lorries and ambulances have no give-way rule of their own at a T; the ghost rule stays as the last resort.
- **Shown** as the NPC world's cars and people: views `kMaxAgents + 2k` (car) and `+ 2k + 1` (driver); `View::id` and
  `View::car` are two bytes, "no car" is `npc::kNoCar`. Car models lent to NPC cars come from two pools (jeep.cpp `npc_cars_init`): 40 for cars that move (`VIBE_NPC_CAR_POOL`)
  and 142 for cars that stand (`VIBE_NPC_PARKED_POOL`, 150 asked; no trucks or ambulances) - a parked car is posed once
  when lent and then left alone. **2026-12-14 (the owner: "cars change when pedestrians step in")**: a parked car that
  drives off KEEPS its model - the entry joins the moving pool and a free moving model takes its place among the
  standing (`npc/car_pool.h`, test `[carpool]`; log `[carpool]` with `VIBE_LOG_COMMUTE`). Before, the model was let go
  and another picked: dents reset, and another kind when every model of its own was lent. And a car the player steps
  into keeps the paint of the model it was shown with (`npc_car_make`: not repainted from the wire's re-kinded look;
  `VIBE_TEST_ENTER_FRAMES`) (its parts keep their matrices, go through the mesh-part path: GPU culling, levels of
  detail, batched draws). At the car park view all 97 standing cars within 700 m were drawn (87 from the standing
  pool). In the ray-traced set a standing car is only within 60 m of the eye, only its body and only for shadow rays
  (rt.cpp "PARKED NPC CARS"; `VIBE_RT_PARKED_ALL=1` the old way): with all of their ~20 overlapping parts in it the
  car park cost deferred lighting 0.36 -> 2 ms and the ground 0.5 -> 1.2 ms (every ray over it walked ~2000 more
  instances; the TLAS was full, 18980 candidate parts for 9067 places). Measured at the car park view (RTX 4080,
  1280 x 720 test window, 90 standing cars drawn): GPU frame 5.2 - 5.4 ms (5.4 ms with no standing pool at all;
  7.0 - 7.6 ms before the fix). Shot drivers: the car rolls to a stop and is
  cleared when nobody sees it. Commuter cars cannot be taken (the take event has a one-byte agent).
- **Network**: host-authoritative; the NPC wire format 7 (30 bytes a view, views not in the world not sent), protocol 20.
- Hooks: `VIBE_LOG_COMMUTE=1` (the graph, routes as planned - lane by lane -, stuck cars, a census every 600 frames:
  where they all are, stuck / off the path / wrong way counts, the step's cost); `VIBE_TEST_DRIVE=<lane>|tower|home`
  with `VIBE_TEST_JEEP=<t>,9`: the player's car is put at the start of the route through that lane (R1 .. R4,
  turn-out, base-mouth-in, ...) and drives it at its planned speeds; `[drive]` lines say how far off the route it is
  and how high over its surface. Test: `tests/test_npc.cpp` "[commute]".

## One space for every vehicle: no vehicle passes through another (2026-12-01)

- **Why** (the owner: "Ambulances can drive through cars. Let other cars move out of the way. And no ghosting. Never."):
  five systems moved vehicles each for itself - the world's traffic, station cars and buses (`npc.cpp`), the commuters
  (`commute.cpp`), the ambulances (`medic.cpp`: they slid along their drive through everything), the quarry's lorries
  (`quarry.cpp`: they saw only each other), the players' physical cars - and several rules let a vehicle drive on THROUGH
  what held it (the commuters' "stuck 40 s / 90 s: drives on through for 6 s", the bus's "stood 40 s: on through it,
  slowly"), so overlaps were by design.
- **`npc/vehicle_space.h|.cpp`** (vibe_core; tests `tests/test_vehicle_space.cpp`): outlines on the ground (middle, yaw, half
  length / width from `car_kinds.h`, height, velocity, flags siren / physical / parked / person) under a key `vs_key(VSys,
  index)`, in a 16 m hash grid. Every system puts its own vehicles in it each step (`World::set_space` - also the commuters -,
  `Medic::set_space`, `Quarry::set_space`; null, the default and the tests', changes nothing). Queries: **the guard**
  `may_move` (a move into anything the vehicle is not in already, or deeper into what it is in, is refused: every
  system's integrator undoes it and the vehicle stands - World `drive()`, commuters `step_drive` near and far, ambulances
  and lorries `drive_step`); **the look** `sweep` along a vehicle's own way (first touch, the other's speed along it;
  moving others swept over a horizon - gap acceptance for passing) with `follow_speed`; **sirens** `siren_for` (a siren
  behind on its way within 120 m and 6 m of its line, or coming toward it) and `siren_near`; `free` (spawn / put-on
  places); `seen` (the players' eyes and view directions); `overlaps` (the check).
- **Rules now**: ambulances follow whatever is on their way and, siren on, pass down the middle (1.25 m left) when that
  strip is free or in the other lane (3.8 m) when nothing comes within the passing time, else wait behind; back in once
  their lane is clear beside and ahead. Everything else makes way for a siren: the traffic as for the police (to its
  shoulder; within 45 m behind it stops there), commuters 1.2 m right and slow / stopped (not in the car park) and hold
  at a give-way line while a siren is within 90 m, lorries 1.1 m right (on a one-lane road or in the yard they only
  stop). Nobody stops while still in the siren's way (the ambulance marks what its look meets: `mark_in_way` /
  `in_way` - it rolls on moving over, and does not hold at a junction) nor for a siren that itself stands (a first run
  had everything round a held-up ambulance stopped for it: a jam nobody could leave). Lorries follow everything. Deadlocks: a commuter stood 40 s leaves the road (home) when no player can see it,
  in sight it waits; a bus stood 40 s with nobody within 250 m is put on along its lane past the hold-up where there is
  room; a world car blocked by the guard 60 s, unseen, leaves the road (as A JAM); ambulances (30 s) and lorries
  (60 s) unseen are put on along their drive where there is room and nobody sees. Spawns ask `free` (world respawn,
  also unseen; commuters leaving home; a taken lorry's replacement).
- **In the game** (`vk_engine/people/vehicle_space_world.cpp`, its state file-local): on the stepping machine, every frame
  (`npc_tick`) the players' cars (all of `jeep_all_` that stand somewhere, flag physical) and players on foot are put in
  it, the eyes set, the systems given it (`vspace_tick`); after the systems stepped `vspace_check`. A client's systems
  are replicas: nothing is given to them. Physical crashes with the player's car stay as they were (`cars_collide`).
  Hooks: `VIBE_NO_VSPACE=1` (off, as before), `VIBE_LOG_OVERLAP=1` (each new overlapping pair deeper than 5 cm, and every
  600 frames a census: NPC with NPC, with a player's car), `VIBE_LOG_SIREN=1` (once a second each siren and what is
  ahead of it on its way: distance, side offset, speed), `VIBE_SIREN_CAM=1` (the eye goes 16 m behind the first
  ambulance with its siren on), `VIBE_TEST_YIELD=1` (once that ambulance is on the course, three 9 m/s cars are
  put 80 / 110 / 140 m ahead of it in its lane; with `VIBE_SIREN_CAM` the `--screenshot` is taken the moment one of them
  stands 2 m or more right of the ambulance's line within 40 m ahead).
- **People on foot are in the space too** (`VSys::People`: this world's people - not those getting into or out of their car
  at its door, nor those inside a bus -, the commuters walking to and from the tower, the paramedics): the guard keeps
  every vehicle out of them and the check counts a vehicle in one. This world's walkers are also put outside the other
  systems' vehicles after each step (`keep_out_of_vehicles`), a commuter on foot waits rather than walk into a vehicle
  (`walk_on_clear`; a parked one he may brush, 4 cm), and the commuters' cars brake for him. A station car that has
  waited 3 s for somebody standing in its way makes him STEP ASIDE (`Agent::aside`: off its way to the nearer side, then
  on with what he did); after 20 s its rough look ahead (a straight box, which also met people beside a curving way)
  gives way to the guard - it rolls only where it touches nobody (before, it drove on through them).
- **Round three (2026-12-01)**: the guard lets a vehicle brush a PARKED one by 4 cm (under the check's 5 cm) - pulling into
  a bay between two; it asks somebody on foot it stopped for to step aside (`take_asides`: this world's people step off
  its way); a commuter car guard-held in the car park eases back onto its line a few cm a step, and one held 3 s by
  somebody on foot backs up along its way (up to 4 m) to give him room; a commuter car stops for a walker only 5 s,
  then creeps on to the guard; a commuter on foot goes round a vehicle in his way (`walk_on_clear`, `Car::p_side`) and
  finishes his walk at the door whatever stands beside it; this world's people are put out of other vehicles in six
  rounds (the last three by their sides) and, if there is no room (a gap between parked cars too narrow), stay where
  they were before the step; the players' parked cars are put only in bays the space has free (`vspace_free`). The
  stuck log names what holds a car (`[commute] car N stuck ... held by the guard (commuter M) / somebody on foot /
  a commuter / giving way`). Measured: 0 frames with an overlap (vehicles and people) in 3600 frames at
  `VIBE_NPC_FAST=10` (~10 min); commuters stuck 40 s: 46-50 a run before, 30 after. The rest were mostly cars pulling
  into a bay whose turn swept the parked neighbour (the tower's aisles are 5.5 m wide, the bays 2.5 m): bay paths that
  swing wide and go in straight were tried and made it worse (in a 5.5 m aisle the swing meets the row opposite) - so
  `pick_bay` took a bay with nobody either side while there was one (until 2026-12-27: "Who parks where" below).
  Measured then: 0 overlap frames in 3600, stuck 13 (none at a bay).
- **Not done**: a station car does not reverse to get round somebody; the ambulance does not reverse to
  get round a blockage; a jam in a player's sight waits rather than resolves.

## The car parks' director: advice, not orders (2026-12-27)

The owner: "make it clean and create a nice algorithmic director", "a director should give advice to NPCs, they can decide to listen or not", "simulate months of traffic", "on all places".

The traffic centre (`npc/traffic_centre.h`) runs the junctions with lights. The **park director** (`npc/park_director.h`; the one instance is `VehicleSpace::director()`) runs the ground everywhere else: bays, aisles, pumps, mouths where two ways meet, a lorry's three-point turn. It replaced the separate rules each system had for that.

- **Ground.** Who wants to turn into a bay, back out of one or turn round *asks* for the ground his car will sweep. He is *given* it when nobody is on it, nobody on foot will be there when he is, and it touches no ground that is given. From the moment he sets off it is his, less what lies behind him.
- **Advice.** Everybody else hears `Go`, `LetPass` (somebody has waited for it, leave it free) or `Stop` (somebody drives there now). Everybody stops at `Stop`. `LetPass` is a courtesy: one in ten never bothers, the others wait as long as their patience (`jam_patience`) lasts.
- **Why nobody waits for good.** Who moves waits for nobody; a courtesy ends; who was given ground himself does not have to be courteous; who waits right before his own turn goes before one who asks from further off (`nearer`); somebody on foot is only asked to let a car pass when that helps it. So there is no circle.
- **Where two ways meet** (`yields`): he who gives way is let in after 6 s, then the other side goes, in turn (`Owed`). A `backs` turn goes across a whole road and back: everybody stops as soon as it is given.
- **A site's own ways** (`npc/site_drive.cpp`: fuel station, beach car park): a driver *claims* his way as far as he can stop and nobody claims what is claimed.
- **Over a road** (2026-12-27, `ParkDirector::go`; `commute.cpp`, where it gives way): who sets off from a side road owns the way over from that moment until he is past it, unless part of it is somebody else's: then he waits. Somebody who had to stop in the middle, for people running by, was closed in by the next car on the main road, and neither could go on.
- **Busy way out** (`stays_in`): with 14 cars on their way out, who would go to his car now is told to stay in a little.
- **Not at the lights.** Nobody overtakes the queue before a traffic light or in the middle of a junction (`npc_traffic.cpp lights_ahead`), unless what stands there stands for good. One who did stood nose to nose with a car turning out, and the airfield's road behind them.
- **Parked means in the bay**: a car that stopped a metre short because somebody got into the car beside it waits up to 25 s for him to go (`kShortOfIt`).
- **On foot.** Somebody on foot is round for the vehicles' space (`vs_person`). A square one who turned between two parked cars dug a corner into one and was refused every step. Who cannot get on for 4 s looks for a way round one corner (`walk_on_clear`, `anew`). A driver who leaves his boxed-in car walks round the others too.

**Junctions, what the months showed** (2026-12-27):

- *The stopping line lay 3.5 m too far on* wherever a lane begins short of the end of the one before it, as every turn at a mouth does: its place was added up from the lanes' lengths, and the way as driven is shorter (`make_path`). A car waited with its nose in the other's lane, that one stopped before it, and it gave way to the one that stood. Places to give way are measured on the way itself now.
- *How long it takes to cross* is reckoned as a car pulls away (`kTurnV`), no longer at 3 m/s all the way; who has stood for 20 s and more takes a gap he would have let go by at first (down to half of `kGapT` spare).
- *Two who turned round at the same time chose the same bay*: it is reserved when the turn begins (`begin_turn`, `drop_turn`).
- *Waved in* (`kLetInAfter`): who has stood at a give-way for 30 s asks the director for the ground, as in a car park, and those who come along the main road are told `LetPass`: some stop for him, some do not. Before, a queue at the rocket's exit stood for up to three minutes in the rush.
- *A lorry's three-point turn is its ground until it is straight in its lane* (`quarry.cpp turned_by`), it keeps off everybody else's, and a second lorry for the same drop waits 45 m before it on the shoulder (`drop_limit`).
- *Nobody overtakes where a side road comes out* (`Commute::mouths`, `can_pass`), and nobody turns in at the fuel station faster than 9 m/s.

**On all places: a car park as data** (2026-12-27; `engine/place_traffic.h`, format in [places.md](places.md#a-places-traffic)). The rocket, the party centre, the hospital, the recycling yard, the viewpoint and the shooting range each have a file with their lanes, walks, bays, hours and staff. The table of places (`outings::Site`) says who comes: staff (medics, technicians, yard hands; at the hospital day and night), and residents in their free hours for a meal, company, a hobby or to visit somebody who is ill (`outings::wish`). Nobody was added for it: every third commuter who worked at the hotel works at one of them. Where there is no door to go in at (`stand`) visitors stand about in the open and run from a gun like anybody else.

**Out on to a road, the same everywhere** (2026-12-27, found by a week of traffic in thirteen worlds after the airbase's gate was widened):

- *Out of a site* (`site_drive.cpp site_speed`): a car waits where its nose is clear of the lane and of a bus in it (`out_clear`, measured from the way itself), asks the director for the ground from there into the lane, and goes when it is given and nobody comes. Before, it looked for a gap only, and who stood was nobody: a bus braked for a car's nose at the fuel station, the car took that for a gap and drove up to its flank, and the coast road was shut for good.
- *A bus into the through lane* where its own runs out (`bus_station.h`, the third `cross_out`): the same. It asks as far off as it takes to stop, so it seldom has to.
- *A bus that waits to turn in* stands with its nose before the corner (`kNose`): turned a little it stood in the lane beside it.
- *Nobody takes a gap that somebody stands in* (`ParkDirector::go`, `stood_on`): a car turned left into the flank of one that waited in the queue behind a bus at its stop.
- *Who stands beside a car is not before it* (`npc_traffic.cpp beside_only`): his outline decides, not his middle. A police car stood for good beside a bus that was waiting to turn, "behind" it.
- *A ground that ends right behind somebody does not hold him* (`touches_given`, `follows`): who pulls out of a bay waits for the one before him, not the other way round.
- *Who came to a stand in the middle of a turn looks again before he goes on* (`ParkDirector::goes_on`): people walk past a car that stands, and one of them was between it and its neighbour when it swung on.
- *Who is asked aside goes to the nearest place out of the vehicle's way* (`npc/step_aside.h StepAside`, for the town's people and the commuters): off the ground of its turn, or off the 5 m before and behind it, off every other ground, and clear of what stands there; along and across the cars about him too, for between two parked ones only straight on is a way out.
- *Somebody of the town on foot before a bus or a car* holds it for eight seconds (`npc_step.cpp`); then it creeps up to him and the guard asks him aside. Both had waited for the other for good.
- *A quarry lorry's new way starts clean* (`quarry.cpp take_way`): the metres at which it is past an obstacle belong to the way it was on. Kept, it drove 2.3 m beside its line over the weighbridge's hut.

**The queue at the launch site's entrance (2026-12-29).** It looked like one lane too few (6 cars a day turn in there). Traced second by second, every long wait began with two cars nose to nose, and none of the causes was the place itself:
- *How far one looks before letting somebody go* (`stops_in`, `kFastest`): as far as the one who comes needs to stop in, at his speed. It was 9 m, or 24 m for a gap: somebody was waved in before a car that did 26 m/s 45 m off.
- *Round the bend* (`between`, `VBox::turn`): what a moving car will cover follows the bend he is in. Drawn straight on, a car half-way round an aisle's corner was "not coming".
- *Asked in time* (`commute.cpp`): a driver asks while he can still stop at the line, not at the line.
- *A queue of commuters is a queue* (`npc_traffic.cpp can_pass`, `kCreep`): nobody overtakes who waits or creeps up. Only the world's own traffic counted as one, and who drove past eight waiting commuters met the traffic from the other side with no way back in. Who stands for good (`OnCourse::forgood`) is still passed.
- *Who has pulled over beside a car is not in its way* (`ParkDirector::beside`): a ground is `kRoom` wider than its car, and a lorry with a car 17 cm beside it was refused for good.
- *Turned round out of sight* (`commute.cpp`): a car nobody sees is put on the lane back only where that is free.
- *A tail that swings out* (`npc_traffic.cpp drive`): a lorry on its way back from the shoulder rolls straight on first when its turn would put its tail into the car beside it.
- *A gap he just fits in* (`step_aside.h`): who is asked aside and finds nothing tries once more with 5 cm to spare instead of 25: between two bays there is a way out.
- *Pumps too close together* (`gasstation.nav`, `plan_visit`): the two places of a lane lay 4.8 m apart, less than a car is long; the second car stood behind the first, engine running, until that one left. They lie 6.2 m apart now, and an empty lane goes before one where somebody fills up.
- *A lorry coming back from the shoulder or off a slip lane* (`quarry.cpp`): it stays over until nobody is where it goes, and wedged at a standing car's flank it backs up to 4 m along its own length (`back_own`).
- *Red light, junction kept* (`commute.cpp at_bar`): a left turn takes its way over the junction 20 m before the stop line; when the light then went red it stood there and still had it, and the side road's car, out at green, waited for it in the middle until the main road had green. Who stands at a bar holds no junction now; the lights change up to 13 s sooner.
- *No room left to pull in* (`npc_traffic.cpp can_pass`): two cars rolled up to a slow queue with 25 m between them; who overtook them found the gap closed and stood in the other lane, nose to nose with what came. The gap has to be there still when he is past them.
- *Waits at the flank of a bus* (`commute.cpp`): the one behind backs up 1.2 m, before a bus or a lorry as well as before another commuter.
  Whatever he stands for himself (2026-12-29): he may be the second in a queue, beside whom a bus pulls out of its stop.
- *Nobody waits for room he does not need* (`park_director.h drive`): "keep clear" held a car back from ground whose far side was full, also when that ground was his by turn and he turned off on it. In the shopping centre's car park two waited on each other for good.

Measured, 13 worlds of 4 days, before and after: 8,565 -> 8,670 trips, 26 -> 0 touches, 938 -> 302 waits over 40 s; long waits and standoffs at the launch site 201 -> 0. Thirteen other worlds, which had had no jam: 8,471 -> 8,452 trips, 231 -> 272 waits. One lane is enough there. Then the last five points above, 26 worlds of 4 days: 17,122 -> 17,125 trips, 574 -> 459 waits over 40 s, 15 -> 4 over two minutes, nobody touched, nobody stuck.

*Measured* after all of this: 13 worlds of 7 days with somebody looking at every place (`near`): 12,748 trips, nobody touched anybody, nobody stood for more than 10 minutes, 6 for more than 2. The same without anybody near (`far`): 15,649 trips, nobody touched, nobody struck, 5 for more than 2 minutes, all at the fuel station. **Run both**: the two drive by different rules, and each had faults the other did not show.

**Measuring: days of traffic without a window.** `vibe_server --traffic <days> <seed> near|far [log] [lights=<junction>] [pass=<x>,<z>] [scene=<t>,<x>,<z>]` runs the real land with its commuters, traffic, fleets and people (`tools/server/traffic_sim.cpp`; one game day is 24 minutes). `near`: somebody looks at every place, so all of it is driven in full. It says who stood for more than 2 minutes (`[long]`) or 10 (`[stuck]`), who touched whom, and per place how many came. `scene` prints everybody around a spot at a time: the quickest way to the first cause of a jam. Thirteen worlds side by side: `bash tools/dev/traffic_months.sh 13 7 near`.

## The jam ladder: nobody waits for ever at a hole (2026-12-05)

The owner: "I noticed a huge traffic jam, all waiting for a hole in the road. Make more alternative actions to make sure people don't remain in traffic forever."

- **Reproduced** (`VIBE_TEST_BOMB=300,1554,1304 VIBE_NPC_FAST=4 VIBE_NO_WORKS=1 VIBE_LOG_JAM=1`: a crater across the forest road west of the interchange, trees both sides, no way round, traffic both ways). Before: 30 - 45 vehicles standing within 400 m of it and the longest wait grew with the clock (346 s at 361 s; the car at its rim never moved). The causes: (1) the heads of both queues "cannot turn round here (no lane back beside it)" and waited for good - only the cars that happened to be last turned; (2) a closed lane was REOPENED by "somebody got round" - a round of something else, or of the same hole in the other lane; (3) the car the bomb fell beside had its nose in the crater's edge: every plan search ended at its first node; (4) a commuter asked the same unreachable parking place every few seconds; (5) a car of the traffic half way back into its lane (`ov` 2) with nothing in its own list ahead was not "jammed", so no rule ever looked at it.
- **The ladder** (`npc/jam_ladder.h`, pure numbers; both systems ask it - `commute.cpp` "THE JAM LADDER" in `step_drive`, `npc_traffic.cpp` after the jam turn): every driver has his own **patience** (`jam_patience`, 0.6 - 1.6 on every wait, the same every run). Rungs, by how long he has stood (`still_t`: since he last made 2 m) and what the road allows: **round** what stands for good (the planners, as before); **turn** in the road where one fits (30 s x patience when the road is known blocked, four times that behind a queue of unknown cause); **back up** along its own way to where a turn fits (only the last of a queue: `last_in_queue`, `back_spot` 15 - 90 m back); **park off the lane** after 150 s x patience - a planned way to a free place 3.6 - 7 m off EVERY lane (the land as drawn, `lane_dist`), then the driver gets out and walks back along the verge (commuters: `begin_on_foot` / `step_on_foot`, the car goes when nobody sees it; traffic: `park_on` in `round_planned`, the car is left driverless off the lane). Failed searches move on to the next place (`jl_park_try`).
- **Beyond the last rung** (`jam_leave`): a car whose search for a place off the lane failed again and again (2 for a car of the traffic, 6 for a commuter) and that has stood park x 1.25 x patience (at most 300 s) cannot move at all: its driver leaves it where it stands as a WRECK (commuter `dead`, traffic `driverless`) and walks; the others pass it as a wreck, the recovery trucks tow it (`World::wrecks`). The one exception to "never in the lane".
- **Turn tokens** (`JamTokens`, in `Manoeuvre::turns()`): one vehicle turns or backs out at a time within 30 m, of either system and either direction - the next in the queue and the head of the oncoming queue give way (`turn_token_wait` in commute's `begin_turn`, `turn_token()` in the traffic's); held while it turns, free 3 s after it was last held.
- **Closures hold**: a closed lane is reopened only by a round of the same thing (within 15 m) in the same direction (`Manoeuvre::note_round(at, dir)`, `since_round(at, r, dir)`, `rounds_since`); a round of unknown direction counts for both. The traffic's `Closed`, the commuters' `blocks` / `doubts` all ask it. When the hole is repaired its hazard goes and the closure with it (as before).
- **Measured** (the same forest test, 12 000 frames, about 9 minutes of game time; the meter `VIBE_LOG_JAM`): 3 - 38 standing within 400 m (it rises and falls: the flow keeps coming and no works fill the hole in this test), the longest wait 244 s by the meter (the car at the rim, left as a wreck), at the end 163 s. Ladder events: 26 turns in the road, 5 backed up to where a turn fits, 8 parked off the lane (6 commuters, 2 of the traffic); 6 cars that could not move at all were left as wrecks. With the works on (the tower crater, `VIBE_TEST_BOMB=300,1934,3975`): the heads turned round one at a time, the road was closed both ways, then filled and open again about 4 minutes after the bomb (the closure lifted with the hazard). Pictures `build/trshot/jam_a2_s0.png` (the head of the queue turning at the crater), `jam_a2_s3.png` (a car on the verge by the sea), `jam_a1_s4.png` (the queue beyond the crater), `jam_a1_s9.png` (the works crew at the hole). Unit tests `tests/test_jam_ladder.cpp` `[jam]`.
- **Hooks**: `VIBE_LOG_JAM=1` (every 10 s per hole: how many stand within 400 m, by system, the longest now and ever; `vehicle_space_world.cpp jam_meter`), `VIBE_JAM_CAM=<dx>,<dy>,<dz>` (the eye at that offset from the first hole, looking at it), `VIBE_NO_LADDER=1` (the old behaviour). `VIBE_LOG_PLAN=1` also says what a car of the traffic that stood 200 s is held by.
- **Not verified / open**: a car of the traffic on a police call (`call`) is not on the ladder (it waits for its officer); a wreck left in the lane in the forest needs the recovery truck (not run with the works on in the forest test); the meter counts what stands, not who has given up.
- **Nose against another car (2026-12-25, `commute.cpp` `step_man`).** Two commuters at the estate's mouth stood for good: one waited for the other, and that one was given the same way forward again and again, refused by the guard for a centimetre. A commuter whose way back onto its route is refused for a vehicle less than half a metre before it now backs up to 3 m first (each step asked of the guard) and plans from there. The "stands at" line in the log names what holds it.
- **[2026-12-05] Follow-up: why the planner found no move, and a car left only when truly boxed in** (`npc/manoeuvre.cpp`, `vehicle_space.cpp`, `commute.cpp`, `npc_traffic.cpp`; tests `[jam][plan]`, `[vehicle_space]`):
  - *Searches of one node* (14 - 21 a run): a car whose start pose stood in no-go deeper than 0.35 m (the bomb fell beside it) could take no move at all. Now from a start in no-go every move that gives more room is a move, down to the start's own depth (`floor_` in `PlanSearch::step`); and when the whole outline stands in a hole's box, free_box's hollow pocket says nothing about which way is out, so the search uses **the depth** (`PlanGrid::depth`: signed, the pocket counted as no-go, two more distance passes in `finish`). 1 such search left in the forest run.
  - *Two cars corner to corner*: free_box also hollowed the other car's corner (its outline + 0.2 m margin), so the plan went straight past it and the guard refused the first move - 96 plans in a row, the car never moved. free_box now leaves cells another vehicle stands on (`held_`, stamped by `block_space`; not people, not holes): the car starts in no-go and is planned out by the rule above. The guard's "out of it" now also lets a move that leaves the two less deep (before: only one that took the middles apart - a car round the other's corner first comes nearer it). The give-up line names the guard's blocker and the gap (`VIBE_LOG_PLAN`).
  - *The car-park aisle wreck after the tower crater* (commuter 35 in commuter 80, gap -4): the same start-in-overlap failures, then left by the leave rule. *Truly boxed in* is now: the planner found no place off the lane again and again (as before) AND nobody moving stands behind it (commuters `last_in_queue(c, true)`, the traffic a mover within 16 m behind) - or it has stood 300 s whatever stands behind. A car that can still back up is never left.
  - *Commuters at a give-way* (waiting 569 s in one run) now enter the ladder after 60 s still; the traffic's park search tries 28 places (7 along x 4 out) instead of the few beside it; a commuter whose park search failed twice backs 25 m and looks for a place off the lane from there (`back_spot` room-only - not yet seen to happen in a test).
  - *Measured* (the forest test as above, 12 000 frames): before (the first ladder) / after: turns in the road 26 / 7, backed up 5 / 7, parked off the lane 10 / 9 (8 + 2 of the traffic / 8 + 1), left as wrecks 3 / 1, planned manoeuvres given up 26 / 23 (179 in the run before the corner fix: two cars refusing each other), 3 - 38 / 2 - 35 standing within 400 m, the longest wait by the meter at t ~ 540 s 244 / 330 s (the car the bomb fell beside was left as a wreck at 244 s before; now it gets out). The run after reached only t 873 s (fewer frames a second beside the owner's game): its longest at the end was 532 s, commuter 184 near the head of the queue, still on the ladder (park searches failed; it had not reached its 300 s leave). Logs `build/trshot/jam_r14.log` (before), `jam2_f5.log` (after).
  - *Tow*: with the works on (`jam2_f0`, forest crater) a recovery truck drove out and winched the wreck at (1592, 1233); further tow jobs followed. The tower crater again with the works on (`jam2_t0`, to t 723 s): 7 heads turned round, 3 cars of the traffic parked off the lane, nobody left as a wreck (before: commuter 35 in the car-park aisle), the hole repaired, 11 plans given up.
  - *Open*: the room-only back-off has not been seen in a test; the meter's global line names the ambulance waiting at the hospital (1831, 3908) as the longest stand - a meter artifact, not a jam; a head-of-queue car can still stand 5 - 9 minutes before its last rung (patience x 150 s to park, then up to 300 s before it is left).

## The brain: one scheduler for every NPC agent's level of simulation (2026-12-04)

The owner: "optimise the NPC intelligence system: central, optimised, not everything in full detail when NPCs are far away." Later the simulation moves to a backend, so all of it sits in `vibe_core` under the server module: the brain is the NPC world's (`npc::World::brain()`), reached through `server::Server::brain()`, fed by `Server::set_players` (ALL players - a host's clients too), and runs the same in `vibe_server` with no window.

**Measured first** (`npc/cost.h`, the permanent meter: `VIBE_LOG_NPC_COST=1` - `=<n>`: every n frames, 600 by default - logs `[npc-cost]`: per system the mean per frame and the worst frame in microseconds, exclusive times that add up to the total; the mean of a frame that ran a step of the NPC world; the worst frame; the agents per level; `vibe_server` prints the same line). The scene: `build/trshot/brain1_a.cfg` - above the junction by the tower at 08:00, `VIBE_NPC_WARM=600`, 220 commuters (71 on the road), 230 agents of the NPC world, 670 views; the test clock (60 steps a second, so every sixth frame runs a step of the NPC world); nobody played from `build\` during the runs, other agents' builds and test runs shared the CPU.
- What it cost: 0.23 ms a frame on average, **1.2 - 1.4 ms in every sixth frame**, 2.5 - 4.7 ms in the worst frame. Traffic 0.45 ms a step for 26 cars on the course, the commuters 0.45 ms, the vehicle space and the road's things 0.2 ms with a worst of 1.5 - 3.3 ms, people 0.08 ms, the lights 15 us in EVERY frame, the quarry 9 us a frame; planner, hits, security, taxi, works, doors, medic: under 3 us each.
- Why: (1) **the road's function** - the game's is a search in the highway's line, three times over for the direction: 2 us a question. A car asked it twenty times a step (lane, bends ahead), and finding ONE obstacle on the course asked it 1200 times: the 1.5 - 3.3 ms frame. (2) **Everything in full detail everywhere**: all 26 cars of the course steered their bicycle model and ran the whole rules of the road ten times a second, 5 km from anybody; the commuters had their own rule (as a car within 400 m of a player, along the path beyond - but every rule of the way ten times a second everywhere); the added sites had theirs (asleep beyond 560 m); the first site's people none. Of 450 people and cars 450 were stepped every step; 40 - 45 are within what a player can tell apart.

**The road as a table** (`npc/road_table.h`, `npc_world.cpp` gives the world `npc::road_table(road)`): the function asked once every metre, read between two samples. The traffic's step 0.45 -> 0.11 ms, the worst frame of the space 3.3 -> 0.15 ms. The unit tests' roads are closed forms and are given as they are (a table moves a car by tenths of a millimetre, and three long tests of the commuters come out differently - they are tuned to the last digit).

**The brain** (`src/npc/brain.h` - the rules at its top, `brain.cpp`; tests `[brain]` in `tests/test_npc_brain.cpp`). Each agent has a slot. Every step its system says where it is and what its state allows (`place(slot, pos, floor, ceil)`); `begin_step()` gives each slot a level, whether it is due in this step, and the time since its own last step:

| level | stepped | a car of the course | a commuter | a person |
|---|---|---|---|---|
| FULL | every step (0.1 s) | bicycle model, the whole rules, the planner | driven as a car (pure pursuit) | everything |
| MEDIUM | every 2nd step (0.2 s) | the same rules a fifth of a second at a time, the guard along the way of each step | moved along its path by the way's whole rules | walks, acts, decides |
| FAR | every 10th step (1 s) | alone on its stretch: carried along its lane at its speed, slower for bends (`cruise_far`); not alone: the rules in fifths | nothing on its way: carried along its path (`far_drive`); else the rules twice a second | timers only (sits, stands, works); whoever moves is MEDIUM |
| ASLEEP | never | | | a site nobody is near (the old rule, now the brain's `Kind::Site`) |

- **The level** is from the distance to the NEAREST of all players, weighted by where he looks: behind his back counts 1.6 times further, within 30 m never (`Brain::distance`). Radii (`Brain::Config`), entered / left: a person FULL 80 / 100 m, FAR 170 / 150 m; a car FULL 230 / 270 m, FAR 480 / 430 m - set beside the replication's bands (a person 10/s to 50 m, 3/s to 120 m; a car 10/s to 120 m, 4/s to 350 m, 1/s to 900 m), so what a client is told is never coarser than its band.
- **What the agent's state allows.** `floor`: the least detail it may have now - a car in a planned manoeuvre, turning round, on the station's ways, a police car on a call, a bus at its stop, somebody afraid or stepping aside: FULL wherever it is; a car in a queue, overtaking, a bus, the police, somebody walking or in an act: MEDIUM. `ceil`: the most detail worth having - a parked car, a commuter at home or at work, somebody not in the world: FAR beside a player too. A state that demands more detail than the agent has is served AT ONCE (`urgent`).
- **Who is due when**: on entering a level an agent's first wait is its slot's place in the level's round, so the agents of a level are spread over the steps; a budget per step (96 MEDIUM, 24 FAR; who has waited longest first, the slot decides between equals) - what does not fit is due next step and its wait adds to its dt: nobody starves, no time is lost.
- **Promotion is seamless** (`npc.cpp` "SHOWN OVER ITS OWN INTERVAL", `World::Impl::show`): a level changes only when the agent is due, at the end of the stretch it was last stepped over. What is SHOWN of an agent (the views, the state the host sends) moves evenly over as many steps as its last step stood for - a little in the past, as every view already is between two steps - and always starts from where it is shown NOW; shown behind where it is (promoted out of turn), it catches up at a quarter more than its speed. So nothing jumps, teleports or passes through anything when a player arrives. The STATE is the agent's own at every level (the same struct, its place on its lane or path): a queue that formed far away is that queue.
- **No ghosting at any level**: a step longer than a tenth of a second checks THE GUARD along the way there (every 2.5 m in `drive`, 3 m on a commuter's path, 4 m in `cruise_far`) - nothing is jumped over. A car is only carried along FAR when nothing of the road's things is on its side of the road as far as it drives and brakes and 100 m, no siren within 300 m, nobody on foot near its stretch (PEOPLE FIRST: the whole rules look out for him), no road closed ahead, not about to decide on the service station; else the whole rules. A commuter likewise (`far_drive`: the look along its path in the one space of all vehicles), and only on the open road - in a car park's ways it is stepped five times a second at least.
- **Nobody told where the players are** (`set_eyes` never called: the unit tests, tools): everybody FULL, every step - the world exactly as it was (all 551 older test cases unchanged). `VIBE_NPC_BRAIN=0` / `brain().set_on(false)`: the same with players - the "before" of a before/after.
- **One rule for "does a player see this"**: `Brain::seen` / `watched` (and the static `Brain::sees` that `VehicleSpace::seen` uses for the ambulances, the lorries and the road works). The commuters' own eyes, `seen`, `watched` and `kNear`, the NPC world's `watched` and the sites' wake radius are gone.
- **Also**: people near the road are a mark on the person (`Agent::ped`), not a list made anew by whoever happened to be stepped; the traffic lights are stepped ten times a second, not every frame (`Server::step_lights`, 15 -> 7 us a frame).

**Rules for adding a new NPC system to the brain.**
1. One slot an agent (`brain.add(Kind::Person | Car)`), kept for the agent's life; a slot is never given back - an agent that is gone is placed with `ceil = Lod::Far`.
2. Every step BEFORE `Brain::begin_step` (the NPC world calls it in `World::step`; a system outside it is given the brain by `Server::brain()` and placed from `Server::step_roads`): `place(slot, pos, floor, ceil)`. Work out `floor` and `ceil` from the agent's STATE, never from a distance - distances are the brain's.
3. In the step: only who is `due(slot)`, with `dt(slot)` - every timer and every move by that dt. Code that is only right for short steps (steering, a controller with a gain) is called in pieces of at most 0.2 s when dt is longer.
4. A step longer than 0.1 s must check the guard ALONG the way (`VehicleSpace::may_move` every few metres), not only where it ends. FAR may skip rules only where it has looked that nothing is there to apply them to; otherwise it runs the rules.
5. State is carried, never rebuilt: the FAR model writes the same fields the FULL model reads (place, heading, speed, where on its way). No "spawn when near".
6. Nothing per step may depend on being stepped every step: a list filled by the agents' steps must be kept on the agent (see `Agent::ped`).
7. What is shown: the system's views go through the world's `show` (a commuter: `Commute::shown`); a system with its own views must show a slow agent over its own interval the same way.
8. "May this happen unseen" asks `Brain::seen` / `watched` (or `VehicleSpace::seen`); no system keeps its own list of players.
9. Give it a `cost::Scope` (`npc/cost.h`: add a `Sys`), and a test with players at several distances: no overlap in the space, what is shown never moves further in a step than its speed allows, the same outcome far and near.

**Threads.** The agents' steps stay on the thread that steps the world: every step writes the one space of all vehicles (hash maps), the planner's passages and the other agents it gives way to - none of it may be written from two threads, so the job system (`engine/jobs.h`, which `vibe_core` cannot see anyway) has nothing safe to take here yet. What would make it possible: the steps reading a frozen copy of the space and writing their moves to be applied afterwards. The brain's own pass is 3 us a frame.

**Before and after, the same scene** (us a frame, the range over five windows of 600 frames; the worst single frame of each window):

| | mean a frame | a frame with a step | worst frame | traffic | commuters | space | people | lights | brain |
|---|---|---|---|---|---|---|---|---|---|
| before | 223 - 255 | 1196 - 1367 | 2478 - 4706 | 67 - 83 | 73 - 83 | 32 - 46 | 13 - 16 | 15 - 17 | - |
| the road's table, lights at 10/s (`VIBE_NPC_BRAIN=0`) | 139 - 157 | 741 - 839 | 1245 - 1665 | 17 - 19 | 69 - 79 | 18 - 21 | 13 - 15 | 6 - 8 | 2 - 3 |
| with the brain | 99 - 113 | 500 - 579 | 811 - 976 | 8 - 9 | 44 - 49 | 16 - 17 | 8 - 9 | 6 - 8 | 5 - 9 |

Levels in that scene: 38 - 44 FULL, 41 - 53 MEDIUM, 356 - 365 FAR, 7 sites asleep; 2 FULL by their state where no player would make them so. Of the 68 commuters on the road 19 FULL, 15 MEDIUM, 34 FAR (carried along about as often as driven by the rules). A frame in which a car asks the planner for a square is 5 ms with or without the brain (seen in two of ten windows).

**Is the world still alive far away.** (1) Ten minutes of their life at twenty times the speed (`VIBE_NPC_FAST=20`, the same scene; that speed is rough on the traffic by itself): without the brain 120 trips done, 391 routes planned, 113 cars stuck, 19 wedged, 1 off its path; with it 127 trips, 388 routes, 124 stuck, 11 wedged, 3 off their path. (2) The unit test's commuters with a player 630 m from their car park: 16 trips in forty minutes against 13 in full detail, none stuck, no overlap. (3) A drive (`build/trshot/brain1_drive*.png`: `VIBE_TEST_JEEP=1,9 VIBE_TEST_DRIVE=tower VIBE_SHOT_SEQ=1500,5`, 150 s): traffic ahead on the coast road, and at the service station - 3 km from where the drive began - a queue with its brake lights on and the forecourt in use; the test's driver ran into the queue's tail, whereupon the station's people were afraid and 60 - 80 of them FULL by their state (levels over the drive: 7 - 15 FULL, 81 - 98 MEDIUM, 342 - 359 FAR on the road; 94 - 108 FULL at the station after the crash).

**Not done.** The ambulances, the lorries, the road works' teams, the aircraft that taxi and the sharks are not stepped by the brain: fleets of a dozen with fixed steps and no dt in their code (under 10 us a frame together; the sharks have their own streaming radius); they only share its rule for "seen". The doors' look at who is near is still five times a second for every door. The commuters' step still makes its lists of bodies and publishes all 220 cars every step (50 us a step). A planner's square asked by a car that stands wedged is 5 ms in one frame, as before (the car AI round's cost; it is the worst frame now). Clients: the levels follow the nearest of all players by construction and the tests give two players - NOT looked at with two instances. Nobody watched a promotion happen in motion on the screen (stills, the tests' bound on what is shown, and counts).

## Crowded navigation tiles

The tile cache builds regions on the navigation worker. A wide strip can touch many narrow
lanes on either side. The original 16 entries overflowed in the area around world tile (109, 25).
One captured layer had 21 neighbours on the final region. A later tile build could fail while
freeing an unrelated allocation.

[The build fix](../../tools/cmake/detour_tile_cache.cmake) compiles a private copy of the
pinned tile builder. It allows up to two rows of neighbours and sizes the temporary edge and
vertex arrays for their actual strides. Revisit these substitutions on a dependency update.
The crowded tile test in [test_nav.cpp](../../tests/test_nav.cpp) splits an open floor into
20 lanes, checks passage through all of them and removes the barriers.

## Navigation (2026-12-10; `src/nav`, `vk_engine/people/nav_glue.cpp`)

**What it is.** One navigation foundation for everybody on foot - pedestrians, shop staff, police and guards in a fight,
later helpers - on **Recast & Detour** (zlib; FetchContent `recastnavigation` v1.6.0; FastLZ for the layers). Paths are
asked of a thread of its own and answered a frame or more later; the game thread never voxelises, never searches.

**The pieces** (no engine types in `src/nav`; the library `vibe_nav`, linked by the engine, the tests and the bake tool):
- `nav_config.h` - the walker (0.35 m round, 1.8 m tall, steps 0.45 m, slopes to 40 degrees), the voxels (0.2 x 0.15 m),
  the tiles (32 m on a fixed grid of the mesh's frame), the areas (ground, paved, road - three times dearer - door).
- `nav_build.h` - ONE TILE from its input: a height grid (the ground), solid boxes (colliders; a box's top is a floor only
  when one can stand on it: not a wall's or a shelf's) and triangles. Voxelised, filtered, eroded by the walker's radius,
  cut into TileCache height layers (a floor under a roof is two), compressed. Any thread.
- `nav_build.cpp` COVER - per tile, from the voxels: every edge of the walkable surface with something solid rising from
  its floor within 1.2 m: 0.8 - 1.6 m high = LOW cover (anywhere along it); higher = HIGH cover, only at a CORNER (within
  0.8 m along the edge the wall ends or drops to low - where one steps out to fire). 1.2 m apart. `npc::CoverPoint`:
  the feet, the way to what covers, low or not.
- `nav_mesh.h` - one Detour navmesh + TileCache: tiles in and out, moving obstacles (upright turned boxes, cylinders),
  path (string-pulled; partial = as near as it gets), raycast, nearest point, the debug edges. Single-threaded.
- `nav_crowd.h` - DetourCrowd on a mesh (corridors + sampled-velocity avoidance) for agents handed over whole. Tested;
  nobody in the game uses it yet (the site people keep their own steering - below).
- `nav_file.h` - a PLACE PACKAGE'S BAKED MESH: `vibe_navbake <package folder> | --all` builds every tile of the package's
  sidecars (`box`, flat `pad`) IN THE PACKAGE'S OWN FRAME and writes `<id>.navtiles` + the manifest line
  `navmesh <id>.navtiles` (a new optional kind: `place_package.cpp`, `named_files` - so a remote package fetches it -
  and the packed index holds a package to the bake's head too: `record_sig`, `index_fresh`; rewrite the index with
  `vibe_placepack --index` after a bake). The land round a package is not in its bake.
- `nav_world.h` - THE SYSTEM, `npc::NavQuery` (cops2's interface, `src/npc/nav_query.h`): the world's mesh in the
  current chart (tiles within 96 m of a player built, beyond 160 m freed), a mesh per package with a bake (in its frame;
  queries carried in and out by `place_frame`, so a package can stand anywhere), obstacles, cover, the thread.

**Rules.**
- *The game thread only copies.* Requests, tile inputs, obstacle lists go into an inbox (a mutex held for a copy); answers
  come from an outbox. `raycast_walkable` is answered at once under a SHARED lock that the nav thread holds exclusively
  only while it changes a mesh, one tile at a time; busy, or no mesh there: the fallback answers.
- *No tile, the fallback.* The fight's fallback is `people/nav_simple.h` (collider rays): paths, cover and rays where no
  tile is (far from every player, before the first tiles). The NPC world asks `request_path_strict`: no mesh = no way,
  and the site's graph walks it as before.
- *The ground is gathered on the game thread in slices* (`nav_glue.cpp`, 0.05 ms a frame): `people_ground` on a 1 m
  grid, water (nobody walks there), the highways' asphalt (road area) and the colliders over the tile (the level's and the
  packages'). The nav thread never calls engine code.
- *Obstacles:* the NPC world's cars, the players' cars, ambulances, lorries, the road works' vehicles, the packages' parked
  cars (their bakes have none). At most 400, the nearest to a player first; a moving one only within 60 m of a player and
  moved at most once a second; at most 24 changes a round (the TileCache takes 64). An obstacle is put again on every tile
  that comes later (TileCache applies one only to the tiles there when it came).
- *Who walks by it:* the fight (`people/wanted_world.cpp`: paths, cover, the line to the cover) and the SHOPPING CENTRE's
  people (`npc::World::set_nav` / `nav_site("pkg:mall/mall.nav")`: a `GoNode` walk - to a seat, a spot, a node - asks a
  path to where it ends, the walker stands for the step or two the answer takes, follows its corners with its own
  steering (round people and cars), asks again after 4 s held up; no answer in a second, or no way: the graph).
  ROUND 2: EVERY SITE's people do so (nav_glue.cpp kSiteNavs: the station, the beach, office, launch pad and gate,
  airfield, quarry, depot, Shoreside, power station, viewpoint, mall); a path that ends short of its place (the sea for a
  swimmer, a seat inside a booth) takes the last steps straight, as the graph did.
- *Which mesh answers* (`NavWorld::solve`): both ends on one package's mesh and a whole way on it: the package's. Else,
  where the WORLD's mesh has tiles at both ends, one path of it (its tiles hold the packages' colliders too): a walker
  crosses a package's edge on one path, and a package's islands are joined (the beach's bake has its decks, not the sand
  between them). Else the package legs and the world's leg between them, as in round 1.
- *Crowd avoidance* (round 2, `npc/avoid.h`, `npc_people.cpp crowd_pick / crowd_avoid`): the 64 people nearest to a
  player (on foot, within 120 m; picked again every 8 steps of the NPC world) choose their velocity by sampled reciprocal
  velocities among their ten nearest neighbours (26 candidates; scored by the wanted and the current velocity, the time to
  touch somebody within 2.2 s, passing on the right) - what DetourCrowd's avoidance does, as a plain function, on the game
  thread with no navmesh lock. Everybody else keeps `steer_clear`'s push; `keep_apart` stays the hard rule for all.
- *Doors* (round 2, `nav/nav_doors.h`): a world door (`npc/door.h`, `srv_world().doors`) within 150 m that stands shut
  and that people do not open as they come (not automatic, not `kNpcOpens`) is an obstacle over its doorway; a locked one
  always; an open one is none. A players' car's front door that stands open is an obstacle beside the car (its leaf).
- *The bakes line up* (round 2): once a package's mesh is in, the tops of its 40 widest colliders - where the game put
  them in the chart - are looked for on its mesh (`NavWorld::nearest_on_package`); the log says how many were found.
- *Host-authoritative:* the host (or a game alone) runs it; a client has no NPC to walk and builds nothing.
- *A new place package:* run `vibe_navbake <folder>` after the script that makes it, then `vibe_placepack --index`. Every package is baked
  since round 2 (designs on plots too: Shoreside's houses); `places.index` is not tracked - each tree writes its own.

**Hooks:** `VIBE_NAV_DEBUG=1` draws the mesh round the player (outline yellow, inner edges dim blue, cover points low green
/ high blue with the way to their cover, the latest paths magenta, the obstacles' footprints red, a line of numbers) and
logs every tile's build; `VIBE_LOG_NAV=1` the log alone (and every 10 s: the game thread's cost, the nav thread's load,
tiles, obstacles, paths, memory, the NPC walks by the mesh, the crowd's walkers and cost, cover asked of the mesh and of the
fallback); `VIBE_NO_NAV=1` none of it. The debug view is DEPTH-TESTED since round 2 (a line whose ends a ray of the
physics' solids from the eye reaches; cached, 2500 new rays a frame); `VIBE_NAV_DEBUG=xray` draws through everything.
`VIBE_NAV_TOUR=<frame>,<x>,<z>,<yaw>;...` puts the player at each place at its frame (one test run, several places).

**Tests** (`tests/test_nav.cpp`, tag `[nav]`): a tile of a small level and its cover (low behind a low wall, high only at
the wall's end), a path round a wall and the ray through it refused, a parked car that closes a gap and opens it again,
two crowd agents that pass each other, a bake written, read back and placed by a turned frame, the thread building the
tiles round a player and answering 50 paths (what asking costs the asking thread), the fallback where no tile is.
Round 2: a shut door closes its doorway and an open one does not (doors people open never do, locked ones always); a
path from the floor onto a package's deck and from deck to deck (the world's mesh joins the bake's islands); crowd
avoidance - two who meet head on pass (0.71 m apart at the closest, radii 0.68), eight who cross a ring all get through
(0.82 m), 0.1 - 0.7 us a velocity.

**Measured, round 2** (2026-12-10, RTX 4080 PC, 1280 x 720, at the beach bar at 14:00, `VIBE_NAV_DEBUG=1`; pictures
`build/trshot/nav2_beach_bar.png`, `nav2_beach_deck.png`):
- the 14 new bakes: 4 - 659 KB on disk (the power station's 202 tiles the most), 3 - 96 ms each to bake; all 15 packages'
  meshes read and put in at the start in 0.6 - 76 ms each on the nav thread, 2.5 MB with the world's tiles;
- they line up: of the tops of each package's widest colliders, 25 - 40 of 40 on its mesh, 0.02 - 0.12 m above them
  (the misses: tops under furniture or too high to stand on - the launch site, the power station, the quarry);
- crowd avoidance: 31 walkers in the crowd, 4 - 12 us a step of the NPC world for all of them (0.5 - 0.8 us a velocity);
- the game thread's nav: 0.05 - 0.08 ms a frame (worst 0.33); the nav thread 1 - 2 % busy; 56 walks by the mesh in two
  minutes, none late, 12 by the graph (no mesh at their ends);
- the corrected run (the station at 14:00, then a 4-star fight at the power station's gate; pictures
  `build/trshot/nav2_station.png`, `nav2_guard_cover.png`): the station's walkers 25 walks by the mesh, none late, none
  without a way, 18 in the crowd; two walks crossed the package's edge (both by the package's leg and the world's leg, no
  failure); in the fight the soldiers asked cover 44 times, every time answered from the navmesh (0 by the fallback), and
  went to it by mesh paths; the game thread's nav 0.06 - 0.09 ms a frame (worst 0.84 at the teleport).
  (The first run stayed at the beach: VIBE_TEST_HOLD pinned the player - the hold is off with VIBE_NAV_TOUR since.)

**Measured** (2026-12-10, RTX 4080 PC, 1280 x 720, the mall and the open land west of it, `VIBE_NAV_DEBUG=1`; pictures
`build/trshot/nav_mall_shops.png`, `nav_mall_atrium.png`, `nav_carpark_obstacles.png`, `nav_open_ground_road.png`):
- a world tile on the nav thread: 3.6 ms mean, 5.2 worst (32 m, a 1 m ground grid and the colliders over it, 3 - 4 thousand
  triangles); the mall's bake: 36 tiles in 14 ms (8 threads), 166 KB on disk, read and put in in 30 ms on the nav thread;
- the game thread: 0.06 - 0.08 ms a frame while a tile's ground is gathered (0.04 ms of samples + 12 000 of the 42 667
  colliders a frame), 0.01 ms when nothing is wanted; asking a path 0.5 us, picking it up 0.1 us (tests);
- the nav thread: 1 - 2 % busy (tiles coming in round a moving player, 240 obstacles, the mall's walkers' paths at
  65 - 100 us each); memory 1 MB for 50 world tiles and the mall's mesh;
- the mall's people: every walk by the mesh answered in time (38 walks in two minutes, none late, none without a way).

### A walker's height on a navmesh path (2026-12-10, agent "sink": "NPCs sometimes walk inside the ground ... like 30 cm, then suddenly it's correct")

**The cause** (`npc_people.cpp nav_walk` + `walk_toward`). A walker's height went in a straight line from his own to
the next corner's (the share of the way he went), and the corner's was held to half a metre from his own *anew every
step*. A path's corners are tens of metres apart where the site's graph had a node every few metres, and they lie on
the navmesh's polygons (voxels 0.15 m high, TileCache layers: no detail mesh - flat over metres of slope). So on any
floor that rises or falls more than half a metre between two corners (the beach's 1 in 20 sand, the dunes' foot, the
way down) the height lagged: 0.5 ln(L / left) instead of the rise - under the sand on the way up, over it on the way
down. `foot_height` (the feet as drawn) puts somebody on what is under him only within `kFootReach` (0.5 m) of the
simulation's height, and never DOWN onto bare ground: so he floated up to half a metre going down, walked in the
ground beyond half a metre going up, and came right at once at the next seat, spot or node (`GoPoint` goes the whole
way to its height).

**The rule** (`npc/foot_height.h path_height`, `tests/test_foot_height.cpp`). *A path's height only says which level.*
Every step of a walk by the navmesh the walker's own height is put on what lies under him where he now is - after his
steering, `keep_apart` and the crowd's avoidance moved him: the higher of the ground people stand on (`set_ground` =
`people_ground`, with a bus stop's strip) and the top of a solid thing in reach (`World::set_floor`: the same ray as
the drawn feet's, `npc_world.cpp npc_solid_under`), the ground also when it is lower (a navmesh is built from the
ground and the solids only). Nothing within `kFootReach`: the path's height stands (a storey without a solid). The
last bit of a path that ends short of its place (a seat in a booth, the sea) keeps the site's height, as before.
The drawn feet's rule is unchanged and smooths a step as before (`foot_follow`, 1.6 m/s).
`VIBE_NO_PATH_FLOOR=1`: as before. `VIBE_LOG_NPC_FLOAT=walk`: every 600 frames how far the feet of everybody who
walks within 60 m of the eye are from what is under them (mean, lowest, highest; and since the start).

**Feet at bus stops** (2026-12-17). The commuter simulation, `people_ground`
and the animator's per-foot `anim_ground_height` probes use the same
`World::Impl::stop_floor` surface. The platform stays level on sloping
roads. Its tiles sit 14 cm above the kerb origin and the 16 cm wide
kerbstone sits 2 cm higher. The lookup preserves higher ground. For
nearby pedestrians, the final leg fit also checks the two ends of each
shoe against the platform. This covers captured steps and transitions
that bypass the normal locomotion solver. With
`VIBE_LOG_NPC_FLOAT=1`, the `[stop-feet]` lines compare each fitted
heel and toe with the surface after animation, every 30 frames.

**Second round, the same day: the worst cases traced walker by walker** (`VIBE_LOG_NPC_FLOAT=walk` now writes a line
for every walker more than 10 cm off: where, what is under him - ground, solid top, close land - and what moves him,
`npc::World::walk_state`: navmesh, the last bit off the mesh, the site's graph, to a seat or spot, a fight). The
measure was right about the ground (on the sand `people_ground` = the terrain = the formula, to the millimetre; the
beach's sand is the terrain, no collider) and wrong about one thing: it took any solid within reach for his floor.
Three causes, all in the drawn feet's rule (`npc/foot_height.h`):
- *A sunbed's end as a step* (the "-0.4 m"). The beds' boxes stand 0.43 m over the sand; paths run along the rows'
  ends, and a walker whose middle was 8 cm inside a box was taken up onto it (the probe reached 0.45 m up) and let
  down a stride later. **A solid is stepped on only when it is a step: `kStepUp` 0.32 m** (`solid_is_floor`; a tread
  is 0.17, a kerb 0.16, the boardwalk 0.27).
- *A site file's height a little over the sand* (+0.12 .. +0.36 m, the graph's walks and the walk to a seat's or a
  spot's stand point). With no solid under him nobody was ever lowered - he floated by that much.
- *... and so not "on the land"* (-0.11 .. -0.17 m): 3 cm or more over the ground he did not get the land's close
  relief (`foot_height_close`, `kOnLand`), which on the sand is 10 - 20 cm: in the drawn sand to the ankles, and put on
  it at once when his height came within 3 cm. **With no solid, somebody up to `kLowerMax` 0.40 m over the ground
  stands on the ground** (the pavilion's terrace without a solid, 0.45 m, stands as before).

**Looked at and left.** The bake's voxel height and the missing detail mesh no longer reach anybody's feet, so they
stay (a detail mesh would cost every TileCache rebuild). The fight's movement (`step_person`, `World::fight`) takes
the ground's height every step already and keeps level on a floor; the drawn feet put him on the floor's top. The
site graph's walks (no mesh, no answer) go from node to node at the file's heights, a few metres apart, as before.

## Turning corners: a walker's way as a curve, and WalkAhead (2026-12-11, agent "turns")

The owner: "people ... when they make a turn it looks very robotic". **Why it was**: a walker went straight at the next
corner of his way (a navmesh path's string-pulled corner, a site graph's node), "arrived" within 0.4 - 0.5 m, and then
swung toward the next at up to 3 rad/s from the first step, his speed dropping to a tenth while the heading was off: a
stop-turn-go at every node, a pivot at every corner, a dead stop while a new path was asked for.

**Now** (`npc/walk_path.h` - numbers only; `npc_people.cpp` `plan_walk` / `follow_plan` / `pass_mark` / `publish_ahead`):
- *The plan.* When a Go* task starts, its corners - and those of every GoPoint after it - are made ONE curve from where he
  stands: each corner an arc with a tangent length of 0.9 s of his pace (0.5 - 2.5 m, at most half of either leg), so a
  gentle bend is wide and a right angle has ~1.2 m of radius. A navmesh corner is the inside of its bend: the arc is moved
  out along the bisector until it passes through the corner; a graph node lies in the open: out by half. Every arc is
  checked with `NavQuery::raycast_walkable` (a site without a mesh: the mesh's "yes"); refused, it is moved out less, made
  smaller, and at last the corner is taken sharp (at 0.35 m/s).
- *Speed along it*: on an arc no more than sqrt(1.0 m/s2 x r) and 1.8 rad/s x r; then braked into it at 0.6 m/s2 and
  back up at 0.8 - he slows BEFORE the bend, not in it. A way that ends at a seat, a spot or a car door runs down to 0.
- *Following*: his place projected on the curve (never backward), the steering point `lookahead(v)` (0.4 + 0.5 v m) ahead
  on it, the planned speed as a cap; avoidance (`steer_clear`, `crowd_avoid`) and `keep_apart` act on top as before. The
  marks (graph nodes, navmesh corners, GoPoint ends) are passed as he goes by them (0.25 m before the arc's middle) - the
  tasks and `at_node` / `nav_i` move on as before; only the last one is "arrived" (0.1 m for a stop). Held up - not half a
  metre on along it in 4 s: a new navmesh path, or (graph) the next mark - as before. WITH A CAR WITHIN 2.5 M he steers at
  the next corner instead of the point ahead (`car_on`): a point a metre ahead beside a car that waits for him pulled him
  back into `steer_clear`'s push, and he edged round it at a crawl while it waited - the site's cars stood for half an hour
  (tests "every car that pulls in drives out again", "commuters go round a hole" caught it).
- *Heading*: `walkpath::steer_yaw` for EVERY walker (`walk_toward`, the crowd's too): at most `kTurnWalk` 2.0 rad/s
  (running 3.0), its rate changed by at most 7 rad/s2 (10 running), slowed in time not to swing past.
- *No snapping*: no stop at nodes (one curve through them); a new navmesh path (`t.step` 0 -> 1) lets a walker run out
  his step instead of standing at once; seat approaches end on the curve, and the stop's facing is published (below).
- A plan not followed in a step (sitting, the crowd took him, a fight ...) is dropped (`step_person_at`).
- Also: `turn_to` (turning where he stands) leaves its rate in `yaw_rate`, and the brain keeps such a person at least at
  medium detail until he is round (`person_need`) - before, one could be left half way round for seconds. STEPPING ASIDE
  for a vehicle turns at the walkers' rate instead of snapping. `VIBE_OLD_TURNS=1`: corners, heading and stepping aside
  as before (to compare).

**The head leads the turn** (`npc_world.cpp`, the life layer's look target): somebody on his plan whose sample 1 s ahead
lies more than 0.3 rad off his facing looks at that point (eye height 1.45 m, look_weight 4, look_id 40) - over a glance
at the player or a car (< 2), not over a guard's watch or a talk. The gaze's own spring turns the head in ~0.5 s, so it
leads the body's turn by about half a second.

**WalkAhead for the animation** (`npc/walk_ahead.h` - read its header comment):
`struct WalkAhead { uint8_t n; float t[6]; glm::vec2 pos[6]; glm::vec2 dir[6]; float speed[6]; };` - samples at
0.2, 0.4, 0.6, 0.8, 1.0, 1.4 s after the walker's last step (world x/z; dir the path's tangent = intended facing; speed the
planned speed), and `WalkStop { stop, pos, dir, in, step }` - where the way ends and the facing he turns to there (a
seat's or a spot's yaw), in how many seconds. Read with
`bool npc::World::walk_ahead(uint16_t view_id, WalkAhead&, WalkStop* = nullptr, float* lag = nullptr) const`
(`lag`: how far `views()` of this frame is behind the samples' t = 0). Per walker a seqlock slot (atomic words): any
thread, no lock, never torn (test). Written once per step of each walker (near ones every 0.1 s); n == 0: no plan now.
**Host only**: the NPC world steps on the authority; a client's replica returns false, nothing goes over the wire
(no protocol change).

**Cost** (`[nav]` log line with `VIBE_LOG_NAV=1`: "ways as curves N planned, X us a step"; measured 2026-12-11, RTX 4080 PC,
the pavilion / launch pad at 14:00, 10 - 13 walkers on plans): 18 - 77 us a step of the NPC world for planning, following
and WalkAhead together (the world steps ten times a second: under 0.01 ms a frame); 2 - 10 ways planned per 5 s. The
NPC world's whole `people` column was 16 - 35 us a frame. Pictures `build/trshot/turns_station*_s*.png`.
**Tests**: `tests/test_walk_path.cpp` `[walkpath]` (arc on the walkable area incl. a corridor too narrow for the wide arc;
slower before a right angle, back to pace, stop at the end; heading rate and its change bounded, follower on the curve;
samples monotonic and on the way, stop pose; the slot under a racing writer) and `test_npc.cpp` "walkers on their
planned way turn at a bounded rate" (a whole site for 6 minutes).

**The body's half: motion matching on the way ahead** (2026-12-11, agent "npcturn"; `anim/future_path.h/.cpp`,
`engine/npc_future.h`, `npc_world.cpp` "THE WAY AHEAD FOR THE BODY"). **Why it was robotic too**: the NPC bodies' motion
matcher was asked with the path the PLAYER's movement model predicts from the velocity now (`predict_trajectory`, wish =
velocity): a corner entered the request only once the body had begun to turn, a stop only once it slowed - so the search
picked a straight step into every bend and the facing turned over it; and five of the eight ways of walking
(`walk_brisk`, `walk_relaxed`, `walk_pockets`, `walk_phone`) are clips played ON THE SPOT while the body is carried and
turned - through a corner their feet swung round under a turning statue. **Now**, for the people near (animation level
0 - 1) on foot:
- *The request* (`CharacterAnimationInput::has_future` / `future`, used by `lower_body` instead of `predict_trajectory`):
  the walker's WalkAhead samples at the database's horizons (1/3, 2/3, 1 s) of the DRAWN moment - the samples' t = 0 is
  `lag - age` after it (`lag` from `walk_ahead`, `age` = the steps since the slot was written: `step_count() - 1 -
  WalkStop::step`), interpolated from the drawn body to the first sample, held at the stop past it; a slot older than
  0.8 s is not used. No plan (and on a CLIENT, where `walk_ahead` returns false): `future_from_motion` - the drawn speed
  carried on with its smoothed acceleration (to a stop), the way and the facing turned by the smoothed yaw rate dying out
  over 0.5 s - so a client's walker is asked the same kind of question.
- *The lean* (`pelvis_and_warp`): 60 % of the sideways lean is the coming turn's (speed x the facing's turn over the first
  horizon, `AnimTuning::turn_lean_ahead` 0.02 rad per m/s2, `turn_lean_mix`): leaning into the corner as it is entered.
- *Starts and arrivals*: the wish is the planned velocity 0.2 s on (zero in the last steps of a stop; zero while a start's
  way leaves more than 0.5 rad off the facing and the body is under 0.3 m/s). With no wish and under 0.6 m/s the animator's
  turn in place has the body: the hips follow the facing after `CharacterAnimationInput::turn_start` 0.3 rad (the player's
  0.7), each foot steps round - a stop-and-turn on the feet, not a body rotating above planted legs, and a start that first
  steps round toward its way.
- *Own ways of walking*: handed to the matcher (the plain walk, which plants the feet and picks a turning step) while the
  way ahead bends more than 0.6 rad or a stop is under 1.5 s off; back after 0.5 s of straight way (the clip's own dwell,
  0.6 s, still holds).
- **What the motion database lacks**: no captured WALKING turn-starts, stop-and-turns or plant-and-turn steps (the
  generated `hy_run_turn_*`, `hy_run_pivot_*`, `hy_run_start_*`, `hy_run_stop_*` are at a run's pace; `walk_start` and
  `walk_stop2` were dropped). The procedural turn in place stands in. Clips that would make starts and arrivals look
  captured: `walk_start_turn_{l,r}_{90,180}`, `walk_stop_turn_{l,r}_{90,180}`, `walk_turn_{l,r}_90` (a plant-and-turn in
  stride), `stand_turn_{l,r}_{90,180}` (stepping round on the spot) - cooked with `--loco` like the run takes.
- `VIBE_OLD_TURN_ANIM=1`: as before (the path's own switch is `VIBE_OLD_TURNS`). `VIBE_LOG_NPC_TURN=1`: every 600 frames
  the way ahead's cost a body and a near walker's whole animation update.
- **Cost**: (`VIBE_LOG_NPC_TURN=1`, the station plaza at 14:20, RTX 4080 PC, two runs) the way ahead 0.6 - 1.1 us a body a frame (the seqlock read and the build; 25 - 59 % of the near bodies on a plan, the rest from their motion), only at animation levels 0 - 1 (within ~13 m full detail, then by size on screen) and on foot: about 10 - 25 us a frame for the near people together. A near walker's whole animation update 45 - 63 us with it against 51 - 70 us without (the two runs followed different walkers: no measurable change); matcher searches a walker-frame 0.00 - 0.10 against 0.06 - 0.15.
- **Tests**: `tests/anim/test_future.cpp` `[future]` (sample timing against the drawn moment for lag 0 - 0.1 s and slot ages,
  a corner in the body's frame at any yaw, a stop's place / time / facing / no wish, the motion fallback straight, turning
  and slowing to a stop, stale samples skipped, old slots refused).

## Everybody his own line (2026-12-26)

The owner: "more natural walking and path following". Measured first (`VIBE_DUMP_WALK=<file.csv>` writes who walks where;
`python tools/perf/walk_report.py <file.csv>` makes the numbers): the curves of the section above were smooth, but they were
the SAME curve for everybody. Of the walking near another person's way, 52 % at Shoreside and 98 % on the hotel's plaza went
within 12 cm of his very line, all of it at one pace: beads on a string.

`npc/own_line.h` moves the planned curve sideways, for each walker by his own measure: a SIDE (most of them some 40 cm to the
right of the middle, so two streams pass without a dodge; the people of a party beside each other), a slow SWAY of about
10 cm, CORNERS cut or walked wide, a PACE a few per cent off the next one's. `walkable` is asked every 0.9 m from the common
line out to his, and he comes in where it says no. No mesh to ask (a far site): the common line. On a zebra 0.5 m at most.

The drivers on foot (`commute.cpp`: `begin_walk`, `own_side`, `walk_pace`, `walk_on_clear`) walk a polyline of their own with
no mesh; they get the same measures with the clearance they ask of the vehicles anyway. Somebody slower on the same way is
OVERTAKEN, and followed at his pace until there is room; a person BESIDE a walker is not in his way (he used to stop for a
tick, walk up, stop again).

| | the same line as another | |
|---|---|---|
| Shoreside | 52 % -> 26 % | |
| the hotel's plaza | 98 % -> 20 % | |

Cost: the walking part of the NPC world's step at Shoreside 92 -> 130 us, ten times a second (0.02 ms a frame). `VIBE_ONE_LINE=1`: as before, to
compare. Tests: `[ownline]` in `tests/test_walk_path.cpp`. **Not done**: the feet of the "on the spot" walk loops
(`walk_pockets`, `walk_phone`) still slide some 10 cm/s.

## The horn, haste in the rain, a crash is looked at (2026-12-26)

- **The horn** (`npc/horn.h`: when; `vehicles/car_horn.cpp`: what a driver sees, and the sound). A driver held up by a player -
  on foot or in a car, nothing that excuses it - taps after 1.7 s x his patience, then twice, then longer, five times at most.
  A hard brake for a player: one blast. Never in an ordinary queue (another car between them), never at a light. A car edging up
  under 1.6 m/s counts as held up. Every machine works it out from its own views: nothing on the network. The three sounds
  (`assets/sounds/horn_small.wav`, `horn_large.wav`, `horn_truck.wav`) are made by `engine/horn_synth.h`; the hidden test
  `vibe_tests "[.hornfiles]"` writes them again. `VIBE_LOG_HORN=1`: each blast; `=2`: every near driver once a second.
- **In the rain** whoever walks in the open makes haste, some more than others (`npc_people.cpp`).
- **A crash is a sight** (`npc/crash_sites.h`: which blow is one; `crowd.h` "A WRECK": who comes and how near): cars that
  met at 8 m/s or more and still stand there draw a few people for up to three minutes. Tests: `[horn]`, `[npc]`.

## Leftovers: the bartender's brows and smile, long sleeves, out of a high cab, a talker's elbow, the keeper's wrists (2026-12-10, agent "left")
Five open items of the MetaHuman / animation rounds. Cook-side changes work on a COPY of the cooked people
(`mh_raw/_cooked/people_mh_left`, tiles `_tiles_left`); `assets/people_mh` of the repo is not changed by this round.
- **Nadia's brows** (`make_mh_people.py` "THE BROWS"; new game.json keys `brow_reach`, `brow_tone`, `brow_blur`, `brow_edge`,
  `brow_grain`; `paint_hair(..., edge, col_grain)`). The brow groom's cards are single hairs, thinner than a pixel at a talk's
  distance: their coverage is dithered to dots whatever the tile does (tried and dropped: fuller locks and a two-valued
  coverage - 28 % -> 10 % of a card's texels in the dither's band at the tile's size, the same dots from the second mip on). The
  scribble was the SHADE under them as much: a grainy fill (the scalp's noise in cover and colour) with a ragged outline (its
  coarse edge noise) and a gap in the middle. Her own now: the shade's edge blurred 2 texels, the outline broken at 0.25 of
  the scalp's, the colour's grain at 0.3, density 0.7, tone 0.62 (the cards' own shade) - a filled, soft-edged brow in one
  colour with the cards' hairs over it. Tried in the game first at density 0.85 / tone 0.6 / no blur: heavy, marker-drawn
  brows (`build/trshot/left_heavybrows_talk_left_*.png`) - the numbers above are lighter than that and were looked at only as
  the painted texture (`left_nadia_brow_paint_master_heavy_final.png`: the master's, the heavy try, the final). Defaults keep
  everybody else's brows byte for byte (the colour formula is the old one at `col_grain` 1).
- **Her smile read older**: the face shapes (`mh_face_shapes.py`, game.json `"face"`, read by `cook()` from the person's game
  file - `make_mh_people.py` passes its own): `"gain"` multiplies `KEY_GAIN` for that person (Nadia: cheek squint x0.7,
  smile x0.9, eye squint x0.85), `"soften"` evens out the moves of `SOFT_KEYS` (smile, cheek / eye squint, dimples, the
  smile pairs) over the skin, welded across uv seams, keeping each unit's largest moves (the mouth's corners) - the cheek
  rises as one soft mass instead of a crease (6 passes: folds evened by up to 4.4 / 5.3 mm at levels 0 / 1), `"turn_most"`
  her skin normals' cap (14 degrees, everybody's 20). And her skin tile (`make_mh_people.py` "YOUNGER SKIN", game.json
  `"skin_smooth"` 0.45): the head picture's fine relief x0.55 (the blurred form kept) and its roughness evened toward its mean
  (0.67). Seen in a real talk (lip sync: "Hello stranger", the answer, "No worries..." - jaw and lips move, the smile is soft);
  the brows in those pictures are the heavy try.
- **Long sleeves** (`tools/character/garments/sew.py` "THE ELBOW STRAIGHTENED FOR THE DRAPE", pattern key `"straighten"`:
  degrees of bend left; `fitted_shirt.json` variant `long` sets 4). The cast's arms are made bent 37 degrees: a long sleeve
  laid round the arm's two lines and sewn under it was pulled across the inside of the bend and closed OVER the forearm. Now
  the body's forearm (its own weights under `lowerarm_<s>`) is turned straight about the elbow in the bend's plane before the
  drape - the joints, the colliders and what the cloth is sewn round follow - and the garment is taken back to the made pose by
  its own weights at the end, the bend included (`pose()` blends the shoulder's and the elbow's turns per vertex; the arms-
  hanging pass, `hang_fix`, works from the made pose and turns only the shoulders). Outfit `shirt_long` (wardrobe.json) on
  Walter over his cargo trousers: drape 181 s; level 0 / 1 / 2 5 572 / 1 500 / 400 triangles; pose sheet (`$MADE/shirt_long/
  sheet_c_walter.png`, `build/trshot/left_shirt_long_sheet.png`): the sleeve a tube to a cuff at the wrist in every pose;
  vertices in the body made 28, hanging 54, up 54, sitting 69, bowing 80 (the rolled shirt's round-3 numbers); the cook's
  clip rule passes (2 / 3 / 20 skin vertices in front at levels 0 / 1 / 2). Not seen in the game.
- **Out of a high cab** (`car_out_high`): a new generated take, "a person sitting in the driver seat of a tall SUV turns on the
  seat to the left, puts the left foot down onto the step and then onto the road, holds the door frame with the right hand,
  steps down and closes the door" (`hy-motion/vibe_prompts/left_out_high.txt`, 3 prompts x seeds 11 / 23 / 37; chosen
  `out_high_a_s23` frames 13 - 126: no wrist over the head at any frame - the old take had both over it 86 % of the time -, the
  left foot down first, the right hand at the door frame's height, standing on the road at the end; the door is shut by the
  plan's own `PushShut`, so the take's last turn back to the door is cut). Cooked through the same line (`fix_climb`: "a climb
  down (its height made again) - moved +10.6 cm onto its ground"); the audit: score 28.0 -> 10.2, skate 55.7 -> 18.9 cm/s, no
  "feet hardly ever on the ground" warning. `build/trshot/left_car_out_high_old_new.png` (`vibe_animbench sheet`, old above,
  new below). Not seen in the game on a car.
- **The bar group talker's elbow every few seconds** (`npc_world.cpp`, the talker's calm arm layer; `engine/loop_time.h`,
  tests `[looptime]`). The talker plays the listening loop's arms over the talking clip at half weight on the CALLER's clock
  (`layer_time`), and `clip_layer` does not fade a timed layer at its wrap - `grp_listen` is not made to loop, so at every
  wrap the arms jumped from its last frame to its first (whatever the talking clip under it; with a glass in the hand through
  the collarbone: the hold layer turns the arm from its parent's turn). Now the layer's place goes back and forth
  (`looptime::back_and_forth`); `VIBE_TALK_LAYER_WRAP=1` as before. Seen before the fix in this round's run: body 282 (talker,
  `grp_talk_b`) right elbow 832 / 1087 deg/s in two frames. NOT seen after (no run left). `engine/talk_calm.h` is not changed.
- **The keeper's wrists in her counter** (`npc_world.cpp`, the limb guard's counter for style 12). `VIBE_LOG_BAR_HANDS` now
  also prints the DRAWN wrists (her own joints after build_fit, the limb guard and the joint limits) and the counter's top -
  the line before is the animator's pose on the canonical skeleton. Measured (top 1.08 m, its edge 0.21 m in front of her):
  in `wk_mix` 9 of 178 wrist samples more than 2 cm past the edge lay under the top, 6 cm on average, 17 cm at most; `wk_slice`
  keeps its hands in front of the edge. The guard's counter was a 6 cm board, and a wrist more than 5 cm under its underside is
  taken as "a hand under a table" (`kTopFull` .. `kTopNone`) and left there. Now it is a block 0.30 m deep under the top, so a
  hand past the edge comes up onto it (`kTop`); `VIBE_BAR_COUNTER_BOARD=1` as before. NOT seen after (no run left).
- **Lesson**: `tools/dev/run.sh` starts the game again (up to four times) when the run leaves no picture - a run that ends
  itself (`VIBE_TEST_TALK_SHOTS` closes the game after the talk) is started again: give such a run its own picture or run the
  exe directly when runs are counted.

## The tour's defects: tow yard, airfield, empty car parks (2026-12-10, agent "tourA")

- **Two ground shapes that only touch leave a band between them.** A `ground sink` fades out over the last 80 cm inside
  EACH rectangle's own edge (`Registry::ground`: the deepest inside of all its outlines), so where two slabs' rectangles
  met edge to edge the ground was not sunk along the joint and came up through the paving (the airfield, between the
  apron and the forecourt at x 1300). Rule: where slabs meet, one rectangle runs 2 m INTO the other - never out over
  unpaved ground (that is a ditch beside the slab). `airfield.places` and `engine/airfield.h kPaved` have the same
  numbers; the area they cover together is unchanged.
- **A place beside a road must clear the road's bank or take its height.** A road lays its shelf and bank over the
  places' ground (met by the land 30 x its width class out: 16.4 m for the depot's 6 m road). The tow yard stood 3 m
  from the depot's access road at 53.0 m where the road is 53.1 - 54.7 m: the bank lay in the yard's corner and the
  drive 0.8 m under the road. It now stands 17 m from the road's middle at 53.3 m with its gate at the east end, and a
  drive laid on the road's own heights (`tools/towyard/make_towyard.pl @ROADH` - measured with `highway::nearest`;
  measure again when the road moves). Its fence has a plinth 1.2 m into the ground.
- **The tow yard's own**: three old cars along the west fence are the package's parked cars (`bay` lines, `parked take
  1 1`), apart from the eight `towbay` places, which all stay free for towed cars; the yard's recovery truck is a
  players' car (`tow_yard.col towtruck`, `tow_yard_truck_spot`, `jeep.cpp init_jeep` - after every other car, the
  first truck of the kind stays the NPC pool's model) with its deck drawn by `works_world.cpp` (slot `kTows`).
  (Why no towed NPC car was seen there until the agent "tow2" section below: a wreck nobody looked at was cleared
  from the traffic before a truck reached it.)
- **Parked cars in a car park** are a package's `bay x y z yaw toward` lines and its `parked` line, with `cars` on the
  near level. The hospital and the power station have them in a sidecar of their own, `parking.col`, written by their
  scripts (the hospital's `bay` lines in hospital.col are the ambulances'). The castle car park is made in code
  (`place_castle_parking`): the package `levels/city/places/castle_car_park` (`tools/castle/make_castle_parking.pl`) holds
  only its bays and wheel stops; its place is home.places' block, whose `at` is the slab's middle and top. The
  players' ambulance stands before the hospital's emergency wing (`init_jeep`, a spot car).
- **The airfield**: the tower's shaft is smooth concrete (`a_tower`) - its texture coordinates were right; the
  board-marked concrete's relief lit along the wall by a low sun read as diagonal streaks - with windows that have a
  dark reveal behind the pane and a steel frame; the wing roof has a box-section verge all round and is painted light
  zinc (`a_roof_l`; bare steel, -2, mirrors the sky and reads dark).

## Traffic after the junctions round: lights, lanes and crossings held to the baked roads (2026-12-11, agent "jx")

The junctions round moved the tower's, the hospital's, Shoreside's, the power station's and the race track's roads, and
the shopping centre's roads and west gate moved the same day. What stands and drives on them was looked over; what was
off, and the check that finds it the next time a road moves. Pictures `build/trshot/jx_*.png`.

**The check: `tests/test_signal_plan.cpp` (`[roadfit]`, `[signals]`; in the quick test run).** Four cases on the BAKED
network (`home.roadnet`; the search when the bake is not today's):
- the tower's lights (`engine/signal_plan.h`): J on the highway's line, the side road square to it; each stop line in its
  lane, right of its way, square across it; the highway's two the same distance either side of the mouth; poles off the
  lanes and (the side road's) behind the footway; the zebra on the side road's line with asphalt under its four corners
  and none 1.2 m past the kerbs, exactly where `road_walk::kerbs` drops the kerbs; the side road's stop line before it;
- the commuters' lanes and turns at the tower's T and Shoreside's mouth (`engine/commute_lanes.h`, the same functions
  `commute_setup` calls): every point at least 2 of 5.5 inside the paving (`highway::distance`), no step turning 20 deg,
  each turn beginning and ending on its lanes, the two turns in ending 5 m apart; Shoreside's last 12 m straight;
- the road graph of the ambulances, lorries and guards (`npc/road_graph.h`, built as medic_world.cpp builds it): no edge
  off the asphalt, and a way from the south highway to both ends of the tower's, hospital's, Shoreside's and power
  station's roads that stays on it (the race track's access road is no line of that graph);
- the shopping centre's marks (`mall.col`) against `mall/main`, `mall/west` and the two public roads: stop lines in
  their half of the road, zebras on the road and square to it, poles on a verge, `main:near` / `main:far` a little past
  their own stop lines and facing their traffic.
At start-up `commute_setup` also looks every lane over for a step that turns more than 50 deg ("[commute] N lanes looked
over: K with a kink").

**What was off, and what changed:**
- *The tower's T was found by the highway's nearest 8 m point* - 1.7 m along the highway from where the road now meets
  it: the two stop lines stood 19.7 and 16.3 m from the mouth. `signals.cpp` now takes the mouth from the road's
  `kSideMouth` record (`signal_plan::plan`): J, the way out, both widths, the corners' radius. No coordinate is left.
- *The side road's stop line lay on the new crossing* (11 m from J; the dropped kerbs are at 10.5 .. 13.5 m). With
  `walk` in home.signs it is 1.2 m before the zebra (14.7 m), its pole behind the footway (it stood in the footway's
  middle), and the corner posts are left out (the kerb marks the corners; they stood on the footway's back edge).
- *The crossing over the tower road's mouth* is a crossing of the tower's junction (`signals_tower_crossing`,
  `crossings.cpp`): walkers go with the highway's green, a car turning in gives way to who is on it; its zebra is paint
  laid with the stop lines (`paint_code_set("signals")`), a walkers' head each side. The navigation takes it as no road
  (`crossing_at`), and the footway strip is already ground to it (the road area ends at 5.0 of 5.5).
- *Shoreside's mouth: the right turns ran 0.7 m outside the asphalt* (6.8 and 6.5 of 5.5: the connector from 14 m before
  the mouth to 9 m in cut the corner). `cm_mouth_turns(.., corner = true)`: turns cornered where the lanes' lines meet,
  as the tower's. Now inside the check's 3.5 of 5.5. The shopping centre's mouths keep their curves.
- *The shopping centre's aisles: the way in ended in a hook* - its curve's end direction was the world's `(-sx, 0)`,
  which since the layout lies turned half round pointed back out of the aisle; now `mp::to_plot(-sx)`.
- Nothing else held a position: the power station's, hospital's and race track's roads are followed from their lines.

**Test hooks made for it:** `VIBE_TEST_DRIVE=road:<id>[:<m/s>[:<metres>]]` drives a road by its name; a test drive
whose car falls 25 m under its route (ground not loaded where it was put) is put back on it;
`VIBE_SHOT_CAM=stops,<from>,<frames each>,x,y,z,lx,ly,lz,...` stands the held camera at several places in one run.
Start a picture run NEAR the place (the settings' player position): after a 2.8 km jump of the held camera the tower's
and Shoreside's roads were drawn without asphalt for the whole run (`jx_far_jump_no_asphalt.png`).

**Open:** the footway has no collision (people stand 12 cm lower: the pavements' round) and no NPC route uses it yet;
in the tower's car park a car that "finds no way on from where its manoeuvre left it" (1808, 4038) held aisle-2 and
`park-in` back to the gate's side; at the shopping centre three cars in turn stood on `mall-aisle-e3-in` at (1305, 1756)
turning into bay 501 (slot 17), held by commuter 139's box - not traced; at Shoreside's mouth `shore-left-in` and
`shore-left-out` each give way to the other (one car stood there); `west:near` has no mark (the near way's head at the
west junction stands 14 m past its stop line); heath.h keeps the heath off the access road's OLD line.

## Traffic faults after the exits round: who waits at a mouth, bays in an aisle's bend (2026-12-12, agent "jx2")

- **Two turns of one mouth never both wait** (`npc.h CommuteLane::rank`, `commute_gives_way`; `commute.cpp` "the
  conflicts of the lanes that give way"; `npc_world.cpp mouth()`). Every `minor` lane had a place to give way wherever it
  met ANY lane - another minor lane too: at Shoreside's mouth (no lights) `shore-left-in` listed `shore-left-out` and
  `shore-left-out` listed `shore-left-in`. Now a minor lane gives way to every main lane as before, and to another minor
  lane only when that one's rank is NOT higher than its own: of two minor lanes that cross, the higher rank waits, the
  lower does not (one rank: both, as before - never give two turns of one mouth the same rank). A mouth's turns: left in
  0 (it leaves the public road: waits for the oncoming lane only), right out 1, left out 2 (waits for everybody). Nothing
  passes through anything for it: the one without the place still follows what is on its own path, and the guard holds.
  With lights (the shopping centre's mouths) the ways out are not minor and nothing changes. Tests `[mouth]`
  (`tests/test_npc.cpp`): the rule; the game's own mouth (`cm_mouth_turns`, cornered) on a straight road - each pair's
  lists; and (slow list) fifty minutes of 80 commuters through it, both left turns in use: nobody stands 90 s, no two
  cars' middles within 1.5 m. That test world did NOT lock with one rank either - the wait "for ever" was the game's.
- **What a car that gives way is waiting for** is in its `stuck` line (`VIBE_LOG_COMMUTE`): "giving way on <lane> to a
  commuter / the course's traffic / another vehicle / a siren, N m before the place at V m/s" (`Car::give_*`, set
  where `clear()` says no). "held by giving way -1 at (0, 0)" said nothing.
- **A bay right after an aisle's bend is nobody's** (`commute.cpp` bay geometry, `kBayBend`). A car leaves its aisle 6 m
  before its bay (`u_in`). For the first bay of each of the tower's rows (Y 54.75; the aisle's curve off the way in ends
  at Y 60) that point is still in the curve: the car came at the bay across the corner - commuter 53 stood at the top of
  aisle-2, 2 m beside the aisle's line and 3 m short of the bay, "wedged", asked the planner for a way back again and
  again ("finds no way on from where its manoeuvre left it"), and aisle-2 and `park-in` filled up behind it to the gate.
  Where the aisle at `u_in`, or 3 m before it (the car is to be straight in its aisle when it begins), does not run as
  it does beside the bay (more than 14 degrees off) the bay is given up; the log lists them ("[commute] N bays given up:
  the aisle still bends where a car would turn in - ..."). Any car park's. Worked out from the earlier run's log and
  the lanes' numbers, NOT traced: what exactly the car touched there (the row's end, or the neighbour) is not known.
- **The slip lanes' tapers and the commuters' lanes, from the numbers**: a lane that leaves for a
  ramp is a curve from 8 m before the ramp's first point to `kBlend` 35 m along it (`commute.cpp` pass 1), from 1.9 m
  to the ramp's middle 5.8 m off the road's centre line. The asphalt's outer edge over the taper runs from 5.36 m to
  8.1 m in 50 m. A car 2 m wide has its outer side at 3.3 m of 5.4 where the ramp begins, 5.7 of 6.5 at 20 m and 6.8 of
  7.3 at 35 m: inside the paving all the way, and on the road's own shoulder until the taper is wide enough. The same
  mirrored where a ramp joins. R3's lane begins 70 m earlier with its line; nothing in the traffic holds a position.
- **Two runs after it (2026-12-12, `build/trshot/jx2_shore.*`, `jx2_exit.*`; `VIBE_NPC_FAST=4 VIBE_LOG_COMMUTE=1
  VIBE_LOG_CROSSINGS=1`, 12 000 frames each), what the logs said:**
  - *Shoreside's mouth*: nobody stood on `shore-left-in`. Who stood 40 s was the head of the way OUT, by the rules:
    "giving way on south-nb to a commuter 58.3 m before the place at 14.5 m/s" / "on south-sb ... 36.0 m ... 13.8 m/s" -
    a gap in both lanes of a busy road (a left turn out wants ~11 s of it), with four or five queued behind. The mouth was
    empty at the run's end. No car held by another turn of the mouth. Open: the gap asked for counts the car at 3 m/s
    all the way over; counting its acceleration would ask ~8 s - not changed (the tower's jam of 2026-12-02 came from
    gaps taken too eagerly).
  - *Bays given up*: 20 - the tower's 18 (the first two each side of four aisles, the first of aisle-2) and 2 of the
    staff car park's 46; none of the shopping centre's 38. No "wedged" / "finds no way on" line at the tower in either run.
  - *The ramps*: no car stood on R1 - R4 or where they leave and join in either run (the log; the one picture caught
    no car on a taper).
- **A lane that begins ON another lane keeps its own shape** (`commute.cpp` pass 1, `kOnLane` 1.5 m; the shopping
  centre's "bay 501"). Traced: cars bound for three different bays stood at the same spot of `mall-aisle-e3-in`, 2 m off
  the lane's line, against commuter 139 parked in the row's first visitors' bay. The aisle's lane begins on the ring
  road where the ring's corner ends; smoothed, the ring's line lay over 0.5 m from that point, so the lane was taken
  for a lane BESIDE the ring and its first 35 m (its turn through the opening, the straight past the first bays) became
  one long lane-change curve - a diagonal over the row. Now a lane change is laid only for a lane that begins more than
  1.5 m off the other's middle (a slip lane: 3.9 m); nearer, its first point is laid on that lane and the rest is as
  given ("[commute] lane X begins d m off the middle of Y: its own turn"). Test `[mouth]` (park-e begins 0.9 m off).
- **A home's own car park gave only a bay with nobody beside it** (`pick_bay`; until 2026-12-27, "Who parks where" below). The staff car park (46 bays, some 150
  people) is always full: each car got a bay beside a parked one, swept its tail turning in and stood 40 s and more,
  held by the guard ("my bay 428 ... it: bay 430", three in a run), the aisle's queue behind it back over the zebra -
  the car that "stalls at the airfield's crossing" (`airfield:car_park_aisle`: a car waited 22 - 25 s, one stood ON it).
  None roomy: no bay - the garage, as when the car park is full. The stuck line names the holder's state and both bays.
- **NOT SEEN AFTER THE LAST TWO FIXES** (the owner's game took the PC): the aisle e3 lane and the staff car park's
  bays are unit-tested / reasoned from the traces, not run again. Check in the next run's log: "lane mall-aisle-e3-in
  begins" (and which OTHER lanes say it - each was a 35 m curve before), no car stuck at (1305, 1756), no "on a bay,
  held by the guard" at the airfield, `airfield:car_park_aisle`'s longest car wait. Eyes: Shoreside's mouth from
  (1716, 88, 2550) yaw 2.356 pitch -0.55; the west ramps were NOT in view from (1050, 76, 1585) yaw 1.571.

## Walking companions

Nearby pedestrians use the existing neighbour list in [social_walk.h](../../src/npc/social_walk.h).
After observing compatible travel for about a second, a sociable walker who pulls ahead
can ease off by up to 18 percent. A small allowance for the next step keeps a pair together
through ordinary stride variation. A projected conflict cancels that preference. Matching a
companion's pace preserves the route through the next corner.

Walkers leave their shoulders relaxed beside someone moving in parallel. On a closing
course they can start turning a shoulder up to 0.55 seconds before a close pass.
The early movement stays below the threshold for a physical bump.
The nearer shoulder turns inward when a player brushes past. The response eases
through the centre so a player directly ahead can cause a pause without a sideways lean.
If a player stops within a step, the walker remembers which side was clear even
when their speed reaches zero. A wall on that side immediately cancels the preference.

[Walking looks](../../src/npc/walking_pair.h) use both IDs and the local animation clock.
One walker looks over first. The other can answer with a nod when both have chosen each
other. Traffic, injury and scripted actions take priority. The gaze layer keeps its usual
neck limits and leaves the feet on their walking clips.

Commuters facing out of a building take their heading from the first horizontal
segment of the return path while still behind the door. This keeps the turn
out of sight and preserves the timing of the walk back to a parked car.

Use `VIBE_NPC_CAM=pair,3.8,14,1.52,1.2` to follow a pair when one forms nearby.
The `walkpath`, `commute` and `anim` tests cover spacing, departures, timing and foot positions.

## Pedestrian decisions and simulation budgets

In a local or host game, press **Ctrl+Shift+I** or launch with `VIBE_AI_DEBUG=1` to show the pedestrian radar. It covers 15 metres around the player, with forward up and rings every five metres. Lines trace up to 1.4 seconds of planned motion. Amber marks an interaction, mint a pedestrian with neighbours and grey the remaining people. The panel selects a nearby interaction first. Its white line connects the selected pedestrian to the person influencing the decision. Scores express relative preference, not probabilities. Only the host has the local decision data. The network packet layout is unchanged.

* `Brain` skips sleeping residents. The site controls waking and the first update does not include time spent asleep. The world can lend unused medium and far capacity across the two levels within 120 updates per tick. The default 96 background full-rate pedestrian slots exclude people within 30 m, state-required updates and vehicles. Distance, direction of view and prior level determine priority. Timing measurements never decide simulation order. `Brain::counts()` reports dormant, borrowed, downgraded and deferred counts.
* `PeopleGrid` collects nearby agent IDs in stable order. The six-metre grid includes parked cars and seated people. The steering and contact checks still test actual distances and floor heights. The detailed set holds up to 64 moving or departing pedestrians, chosen every third simulation step from observer positions even while driving.
* `social::Mind` keeps eight recent encounters and the last selection time of six leisure activities. Patience, sociability and preferred space depend on identity and appearance. Visitors and floaters score available activities when planning. Other roles retain their job and schedule rules. For ordinary walking, yielding, following a slower walker, passing and keeping pace are short-term choices. Multiple converging paths defer speed control to reciprocal avoidance. On a blocked detour, the walker tries the other side and can wait.
* `social::Cue` reaches the local animation through the displayed view. Both motion matching and in-place pedestrian loops apply the shoulder response. Scripted actions and seated poses keep their own animation. The grid and decision history live in simulation state, never in the render thread.

For regression checks run the `[brain]`, `[walkpath]`, `[nav]` and `[anim][gait][pedestrian]` Catch2 cases. Check two people passing a stationary third person, opposing streams, a right-angle crossing, a small group converging and a driver observing a crowd. At the edge of a busy site check that seated guests do not occupy detailed walking slots and that a second snapshot in one tick leaves the displayed position unchanged.

### Walking around players

The host and the dedicated server supply on-foot positions to traffic and pass the same positions, player IDs and horizontal velocities to the pedestrian simulation through `World::set_walkers`. Position-only callers describe stationary players. The simulation treats nonfinite velocities as zero and limits prediction to 10 m/s. Replicas use the existing movement snapshots.

* The 64 detailed walkers share a limit of ten neighbours per walker across NPCs and players. `WalkNeighbours` filters by a four-metre horizontal radius and a 1.5 m height difference. An NPC may share avoidance with another moving NPC. The solver gives the full responsibility for avoiding a player to the walker.
* In an isolated crossing a calm pedestrian estimates when the player will clear the route and adjusts pace to go behind. A stationary player can be passed immediately. The solver tries the tangents around the player's personal space and a short outward sidestep at close range. It can retry on the other side of a blocked path. The final stride respects the player's physical radius during the turn. Players can still move into the walker.
* Town pedestrians retain their itinerary. Hikers check a detour against terrain and exclusion zones and keep their original destination. Scripted movement such as track running uses its own path.
* A negative cue peer below −1 identifies a player for a brief passing-side preference. This value never indexes a town resident. Ctrl+Shift+I shows the active decision and labels the player. The `[walkpath]` cases cover both crossing directions, a stationary player, a late stop, a head-on encounter, blocked sides, a hiker and the shared neighbour limit.

### Resident schedules and local encounters

The host calls `World::configure_town` before `populate`. The home map requests a housing census by passing zero. Explicit simulation counts range from 512 to 100,000. The 512 agent slots still include vehicles and special roles. An inactive resident has no skeleton, path or physics body. Each eligible visitor slot draws from its own disjoint pool on site wake. A site cannot swap an identity while it stays awake.

A sweep starts on a new ten-minute game-time bucket or a weather change. It processes up to 1,024 schedules per simulation step. Time and weather are sampled once per sweep and unchanged samples skip the next sweep. The synchronous job callback partitions independent writes. The host applies demand changes in resident order. Nearby people evaluate current needs directly. The director uses district demand and player distance to choose one local event, with invitation, gathering and dispersal periods. Activity weights depend on available authored spots. A reunion can seed a later event through the 128-entry signal history.

The local host saves a favourite activity, one friendship and a shared attitude toward players per resident in `<settings path>.town`. A dirty snapshot is written asynchronously at most once a minute and flushed on shutdown. Invalid or incompatible files disable saving for that session. There is no per-player reputation database. Replicas receive normal movement through the existing protocol. The extra conversation cues, debug information and greetings are host-local.

Use Ctrl+Shift+I or VIBE_AI_DEBUG=1 to see active people, deferred updates, conversations, queues and the current event. The NPC cost meter includes a town category. The Catch2 tag `[town]` covers parallel sweeps, persistence validation, event phases, shopping centre interactions and upper-body motion on the shipped rig.

Local dialogue uses one spatial channel. **Town voices** (2026-12-27): every line of the table in `src/engine/town_voice.cpp` is recorded in eight voices, four women and four men: `assets/voice/town/<voice>/<line number>.ogg`. A resident has one voice for good, by who he is; whoever answers a voice like his own takes the next one, so two who talk never sound the same. After adding or changing a line run `bash tools/voice/make_town.sh`: an open speech model on this computer (its place and licence are in that file) speaks only what is new. A test counts the files (`[voice]`). Ten decoded clips are kept at most. `VIBE_TEST_SAY=<line>` plays the lines in turn beside the player. MSVC Windows builds synthesise a missing recording with an installed SAPI voice; subtitles work without either.

### Groups, stories and object approaches

Visitor, shopper and floater slots at one site can form families of three, couples or pairs of friends. Families and couples share a logical address. Friends retain separate addresses. These are simulation IDs derived from slot layout and seed. Workplaces are logical destinations within districts. The system does not generate new buildings or reserve a rendered body for each resident.

Followers try to reserve a separate neighbouring anchor of the same type, subject to availability and shop hours. The motion query anticipates the final orientation of the seat or counter when walking towards it. A fast walker on a crossing course can trigger an eligible door early. Existing door permissions and occupancy checks still apply.

The director considers recent activity, the previous site and the previous event. Each simulation step permits up to 24 conversation partner searches with a rotating starting point. The radar reports searches and deferrals. A disagreement or request for directions can lead to a follow-up when the pair meets again. Save format town2 reads town1 files and validates reciprocal story records before accepting an update.

Ambient facial poses use the existing emotion table. Mouth shapes follow the dialogue text scaled to the audio stream clock, or the simulation phase if inaudible. A very close encounter with opposing traffic can produce a brief shoulder reaction with a 25-second cooldown.

Run the Catch2 [town] cases to exercise schedule changes, save migration, dialogue, object approach and doors. The shopping centre case samples 240 one-second intervals and prints median and p95 CPU wall time for simulation only. The groups value is a peak. Shared, stories and approaches are sampled observations, so a sustained interaction may contribute multiple times.

### Tower residents, commerce and replay

The tower and Shoreside supply the home map housing inventory. Its 72 slabs include three podium levels. The 68 residential floors skip story floor 33. Eight logical units on each floor give 544 addresses. The tower budgets two people per flat on average and allows up to three to keep families together. The 1,088 tenants include the assigned drivers. With the default population the second 512-slot cohort is reserved for the commuter fleet. Drivers travelling to the shopping centre are excluded. Three of every four candidate driver slots at the tower use the reversed workday, with departure times from 06:30 to 10:15. Drivers retain their cars, assigned route and parking logic. A counter based on the last completed snapshot counts drivers inside. Other occupancy uses staggered schedule estimates.

The real walk runs from the parking aisle through the entrance and around reception to lobby lift B. The indoor stay beyond this landing is abstract. The player lifts and story apartment are unchanged. The tower test samples the route against the packaged collision boxes and floor pads at 10 cm intervals.

The loader links queue and clerk positions by matching their counter surfaces. Shoppers reserve a staffed position and check again on arrival. A shared 2.5-second service clock coordinates the two hands where free. Leaving early cancels payment. Each district shares one inventory. A successful sale costs 4, 6 or 8 simulation credits depending on stock. Four units arrive per game hour up to 40. Workers earn 12 on entering work after a home period. News of a sale or rejection loses strength at each conversation. Disputes and apologies change mood and willingness to listen.

Save format town6 reads town1 through town5. The additional records store cash, shift status, mood, social influence and district inventories. Only an authoritative local world writes this file. The street observation pass staggers traffic, roadwork and surface checks over five ticks for nearby eligible outdoor agents. It uses the weather system's puddle level and up to 16 active work sites.

Ctrl+Shift+I opens the radar. While open it samples up to 96 nearby people twice per second for 30 seconds. Ctrl+Left and Ctrl+Right step through the buffer. Ctrl+End returns to live observation. Replay freezes recording while the simulation continues. Alerts count current prolonged movement stalls, long queues and invalid positions. The radar replays local decisions and positions only.

### Occupancy, deliveries and public events

The host combines the daily schedules of tower households with observed driver positions and excludes residents seen outside. The resident walk ends at lift B. A new arrival at an empty apartment has a 6–9 second travel delay before the lamp fades up, subject to that household's sleep hours. Each floor has eight four-bit levels in one word. The 68 words occupy 272 bytes in the scene block. Floor 33 keeps its authored interior. A close pane may show an animated procedural silhouette. Distant panes and the far card use the same aggregate brightness. The local light list scales the existing sections. Replicas and worlds without tower simulation retain the static window shader. Rebuild the entire shader set together with the executable after this scene layout change.

The commute planner builds lists of neighbouring bays at setup for clearance and manoeuvring checks. It adds braking distance on fast closure and leaves more space for faster traffic at merges. A subset of shopping-centre routes use delivery vans. The courier carries a box on the inbound walk. Finishing the walk supplies up to 16 units to the least stocked shopping district. Empty districts stop taking checkout reservations. The hourly stock recovery still runs for places with no active road connection.

A delivery can prompt a market when the player is nearby. After dispersal the director can follow up with a street performance at another active group location. Weather and nearby eligible visitors determine whether the event can start. Up to four performers and eight spectators share the scene. Street music uses one spatial stream with an original 105 BPM whistle and clapping pattern. VIBE_NO_STREET_MUSIC=1 mutes it. Player dialogue interrupts ambient speech. An answer must match the initiating pair and expected line.

The local frame controller smooths real frame time. Sustained pressure reduces non-urgent work in two steps. The schedule sweep processes 1,024, 768 or 512 identities per simulation tick and partner searches have limits of 24, 18 or 12. Recovery takes longer than throttling. The radar reports these budgets, tower lights, district closures, deliveries and spectators. Sampled QA flags close body overlaps, implausible position changes and repeated gaps above a solid floor. These alerts are diagnostic hints. They do not reposition people.

Use the [town], [door] and [commute] Catch2 cases. For a graphical check on a compatible Vulkan host, observe the tower before sunset, after the evening arrivals and after midnight. Compare the mesh and distant card while moving away. Check the story apartment and hospital separately. Visit a staffed till and follow a van into the mall. The commuter fixture tests the supply handoff on a synthetic road loop.

### Shoreside front gardens and north square

[Frontages](../../tools/residential/frontages.py) builds the balcony rails, troughs,
laundry, covered entrances and house gardens with the existing near models. The
produce stall at (1944, 48.64, 2574.5) has a single local light. Its bulbs use
the street lamp brightness curve and stream out with the other small props.
The vendor faces the queue. Bench seats stand 45 cm above the paving. Each
porch position uses its own landing or path height.

Run [make_shoreside.py](../../tools/residential/make_shoreside.py) in Blender,
then run a rebuilt `vibe_navbake levels/city/places/shoreside`. Rebuild the tool
after changing the Recast settings in CMake. The tall blocks need a larger
temporary list of overlapping regions during layer construction. A failed
tile now stops the bake before it writes over the last good navigation file.

Keep the path continuous under shallow front steps and merge adjacent paving
at the same height before export. The ends of parking bays otherwise divide
the sidewalk into pieces too narrow to walk on. The `resi` tests check the
baked paths from the square to 34 porches, both dog walks, all three buyers
and the vendor, as well as a player's walk through each house design.

### Homes and daily life

Shoreside extends north to world Z 2536. There are 28 houses and six five-storey blocks. Each landing opens onto two apartments. The inventory reads plot numbers from the package and beds from each design. A bed at least 1.40 m wide counts for two. A `#unit` line before the beds of an apartment gives it a separate number within its building. The 88 homes provide 212 places. The tower adds 544 logical apartments. Floor 33 stays reserved. This gives 632 addresses and a target of 1,300 residents, with 1,844 places at maximum occupancy. The four officers' villas are excluded.

All resident profiles are adults. Generated profiles are 19–73 years old and authored profiles must be at least 18. Shoreside uses up to one physical resident per entrance, subject to the shared agent budget. A resident walks to the porch. Inside the home the simulation switches to domestic activity, with one authored mattress per entrance for the night pose. The switch is discrete. Visitors use the same threshold and stay for 30 game minutes. Two outdoor destinations support dog walks. Dogs are animated in their handler’s frame without independent pathfinding. The produce counter uses the district stock and the buyer’s own pantry.

On the home map, salaries vary by occupation, some contracts change fortnightly, and the rental market changes every four weeks. Weekly rent preserves a grocery reserve. Residents in arrears can move to a cheaper tower vacancy if they live independently and have no fixed commuter destination. Saved leases are applied in ascending rent bands after allocating reserved homes.

The separate skyline stream reads at 3,200 m and releases at 3,800 m. Its worker merges the six far designs using plot colour and window lighting. Full designs and streets read at 720 m and release at 900 m. The renderer waits for both before replacing the skyline. Neighbouring shells have staggered thresholds and a 12-frame complementary dither when batched rendering is available. Apartment furnishings use separate unit groups. Inside the building, slabs and partitions limit the visible units. Outside, the ordinary depth pyramid handles the window views.

The town file retains historical identities beyond current housing capacity as inactive records. They consume no schedule slots. A request from an archived issuer releases the active quest slot. The file header counts retained records, whereas the simulation statistics report active population capacity. Rebuild Shoreside with `blender -b --python tools/residential/make_shoreside.py` and then `vibe_navbake levels/city/places/shoreside`. Rebuild any distribution package index.

Each life records the last processed game minute, meals, food stock, stress, work shifts, last place and social contact. At wake the simulation applies crossed daily deadlines before choosing a visible activity. Only nearby people reserve chairs and request routes. An off-screen grocery order uses household funds and replenishes the pantry independently of shop inventory. An observed transaction also affects the shop. The clock comes from the game time of day. A backward jump of more than six hours counts as midnight. No elapsed time is inferred while the game is closed.

The long-run test compares 3,000 hourly samples with a single catch-up. A separate 100,000-person test saves partway through a background sweep and wakes a distant resident early. The housing tests check every address and the migration of an old 10,000-record save.

### Talking to residents

In solo play or on the host, look at a calm visitor within 2.6 metres and press E. Authored conversations take priority. Say hello, ask about their day or offer a favour. A favour asks you to greet one or two distinct neighbours. The last greeting completes it automatically. Return to the issuer to cancel. The local player's bonds, district standing and pending favour live in the town save. Remote players have no separate bond records.

Choose "About us..." to invite a willing neighbour. One person can accompany the player for up to five minutes within the local walking network. Stop near a display to browse or sit beside an available seat. In solo free roam, a nearby companion can ride in the passenger seat. When the companion is beside a clear passenger door and the player uses the driver door, entry and exit use the vehicle animation plan. Other cases retain the direct pose transition. If there is no suitable walking node near the destination the companion returns to their own schedule. The outing ends on reload.

Edit `levels/city/world/residents.cfg` directly to override generated people. Each row gives the one-based resident ID, age from 18 to 110, outgoing flag (0 or 1), name, occupation and interest. Quote fields containing spaces. Use up to 32 bytes per text field and keep the file below 256 KiB. Save the complete file in one operation. Worlds configured with a town save check for edits every three simulation seconds. Duplicate IDs and invalid rows leave all previous profiles intact. A conversation already open keeps its original lines.

## Traffic offences and police witnesses

The host checks the driver of each occupied player vehicle in `wanted_world.cpp`. A passenger, a change of car, a teleport or a stale network sample cannot produce a crossing. The front bumper must move across the inbound stop line in its own lane while the light is red on both samples. A queue blocking a green junction does not count. Driving at 90 km/h or more for 0.75 seconds within 55 metres of a signalised junction on an approach also counts.

An officer on foot or a crewed patrol has to see the offence within 55 metres. The same test applies when a player takes over an NPC vehicle, including after an AR unlock. The officer's forward view and a ray through the static world determine visibility. Speed checks repeat at most four times per second while speeding continues.

A collision with a crewed patrol requires both an inward driver speed and a closing speed of at least 4 m/s. An officer knocked down on foot reports the impact from 3.65 m/s when the driver contributes that much speed. A gentle nudge earns no stars. Greater injury and fatalities retain their existing severity.

These offences set a minimum of one star. They keep an ongoing search active and leave a higher level intact. While the only star comes from traffic, police handle it alone. A gunshot or a more serious offence restores the usual rules. The host sends the reason to the driver in the wanted event. See `src/engine/traffic_law.h`, `src/game/wanted.h` and the `[roadlaw]` tests.

## Saving and resuming a world

The game thread captures a consistent world at each autosave, including independent copies of the commuters' routes. One [background writer](../../src/engine/live_checkpoint.h) owns the captured data while it encodes the routes and live file, computes the checksum and replaces the backup and primary. An autosave that comes due during a write waits for a later frame. A manual save or shutdown waits for that write to finish before saving the latest state. After recovery from a backup, the writer preserves that backup until a new primary has been written successfully.

In free roam, open the pause menu and select **Save World**. The host writes the player settings and finishes the pending town write. An ordinary shutdown does the same before the Windows fast exit. During play the player checkpoint runs every 60 seconds, and a dirty town is snapshotted asynchronously at roughly that interval. A road incident brings the next town snapshot forward to within three seconds of simulation time when the writer is available. The host also writes the live checkpoint on a normal settings save. The game clock advances on reopening according to elapsed wall time and the configured day length. A disabled day cycle or zero day length keeps the saved time. Moving the system clock backwards grants no extra time. A forward jump is limited to one year of real time and one year of game time.

Keep the following files together when moving a world.

- `vibe_settings.cfg` contains the player's position and view, clock, weather and settings. The optional `resume_v1` line holds health, cash and the last locally controlled vehicle. The model key and slot must agree. The location must pass the ground and clearance checks. The vehicle starts at rest on the parking brake. A returning driver takes control once the car settles. A fallback position by the door replaces the chase camera position.
- `vibe_settings.cfg.town` contains the resident archive, shops, community, event phase and remaining time, parked commuter reservations, eligible seat and standing reservations, recent road incidents and recovery dates. A custom `VIBE_CFG` selects its own matching town.
- `vibe_settings.cfg.live` contains the time stamp, moving vehicles, damage and active ragdolls. A custom `VIBE_CFG` selects its own matching file. The loader uses `.live.bak` when the primary fails its checksum. If both copies are invalid the game leaves those files untouched. A world saved before the live checkpoint was introduced starts recording it on the next save.
- `vibe_settings.cfg.town.bak` holds the previous successful snapshot when available. The writer stages each replacement beside its destination. On startup the loader checks the seed, limits, resident references and checksum and tries the backup if the primary fails. A failed recovery leaves both files untouched. Towns from versions 1 through 6 are read and upgraded on save.

[Continuity](../../src/npc/continuity.cpp) keeps the last 48 road incidents and at most four recent memories for each affected resident. The owner has a persistent identity. Session peer IDs are removed when writing the file. [Town simulation](../../src/npc/npc_town.cpp) chooses up to eight nearby witnesses using height, field of view and a bounded obstacle check. Temperament affects reactions, conversations, helping, road caution and following gaps. Crowds use existing phone, concerned, pointing and kneeling actions. Critical supply routes recover with time or a courier arrival.

[Daily life](../../src/npc/daily_life.cpp) applies sick leave, meals during treatment, visits, weekend shifts and return to work in game minutes. A serious surviving impact can affect gait for three game days. Live falls and wounds take priority. Bit 6 in the pedestrian mood byte carries the longer recovery on the existing network view. The host owns the town. Guests render the shared world without replacing their own resident file.

The files are individually replaced. A power loss between writes can leave different checkpoint times. [Live world](../../src/engine/vk_engine/core/live_world.cpp) and [the binary archive](../../src/game/live_archive.h) rebuild each simulation from its saved fields. They discard incompatible parts when the road network, model cage or skeleton has changed. Only the authority saves the live world.

- Cars, buses, patrols and commuters resume their routes with saved positions, headings, speeds and displayed poses. Ambulances, quarry vehicles, road crews and recovery trucks keep their journeys and job progress. Traffic starts moving again when the game runs. The game does not integrate every missed physics frame. Short manoeuvres and avoidance decisions are replanned. Cars transferred to the playable fleet are re-created before the normal driver check.
- [Vehicle damage](../../src/engine/live_damage.h) preserves the deformed cage nodes and beam rest lengths at native float precision, panel damage, marks, glass, hubs, steering alignment, running gear and fire state. Old debris and GPU particles are not replayed. A fire ages in real seconds while the clock runs. A fuel tank can burn through offline. Its blast does not fire again when loading.
- Each active ragdoll keeps eleven body shapes, their joint settings, linear and angular velocities, positions, rotations, the original skin pose and fall progress. The loader creates new physics handles and a local ground surface. Survivors get time to recover while away. After 20 seconds away they can return to their routines with the town's injury record. Existing cleanup applies to old, distant bodies. Nearby bodies can remain until collected.
- Time away advances the resident calendar, treatment, memories, timed events and restocking. Residents catch up through the ordinary daily routine updates. Traffic and physics resume at their checkpoint. Saving is also exercised through `VIBE_TEST_MENU=dosave:<frame>` with an isolated settings path in the test directory.

Run the `[live]` tests to check positions, route continuity, service jobs, damaged cages, fire timing, corruption and clock handling.

## Parked vehicle damage

A damaged traffic car can leave the model pool and stay out of sight
through several saves. The [checkpoint](../../src/engine/vk_engine/core/live_world.cpp)
stores the accumulated time out of the pool in a `VIBEPARK1` prefix
inside that car's damage record. The loader removes it and adds time
away once. On return, brake cooling, punctures and fire use the whole
interval. Active models and older records have no prefix and start with
zero parked time. Builds predating this change can skip the affected
car's damage while still reading the rest of the world.

### Lives of their own: goals, people, outings (2026-12-26)

There is no central brain that steers everybody. Each resident decides for himself from his own state; what is shared is the way there (the drivers' planner over the lanes, the sites' graphs and meshes).

- **Goals** (`npc/lives.h`, `npc/lives.cpp`): one at a time - save for something (a bicycle, a camera, a guitar, a trip, a car), a better post, make up after a row, meet people, find somebody, get good at the hobby, get fit, rest. Chosen by character and situation, worked at every evening in `Population::settle` (`live`), reached or let go, and each leaves something: a thing owned and the money gone, a rank (and wage), a skill, a pace. `Day::goal` bends the free hours, never work, meals or bed.
- **People** (`Population::kin`): stranger, known, friend, family, date, partner, a rough patch, ex, rival. For two who could be a couple (`pair_hearts`: near in age, both free) and for colleagues and club mates it is a pure function of the pair and the day (`chapter`, `company_of`): nothing to store, the same from both sides. In 60 days about one pair in five parts; some stay together all the time and some never begin.
- **Where it shows**: whom somebody talks to and keeps away from, what the two say (lines 37 to 62 of `engine/town_voice.cpp`, spoken in pairs: `ui/encounters.h opening`), what a resident answers when asked what he is up to and with whom he spends his time (`game/resident_dialog.h`), who comes along to a site when his partner is there (`town_bind`), a couple that sits and stands together (`partner_here`).
- **Outings** (`npc/outings.h`): a driver off duty who is hungry, short of food, or wants company or his hobby drives to the shopping centre, the tower, the circuit or any place with a traffic file, parks, stays a while and drives home, or straight to work when his shift begins. On the way home from work he may pass by the shops. Five bays always stay free for those who work there. `VIBE_NO_OUTINGS=1` turns it off. In the rush hours (6:30 - 9:30, 15:30 - 18:00) at most six are out at once (`most_out`), else 28.
- **Couples share a home** (`housing.cpp move_in`, 2026-12-27; test in `[lives]`): two who are partners on a rent day and were three weeks before live together from then on: the one with the dearer rent moves in with the other, if there is a bed free. Each pays three fifths of the rent. When it is over, whoever moved in finds a flat of his own. Families, groups of friends, the commuters and the quarter's walkers stay where they are. In the home map about eighty couples share a home after half a year. `History::life.lease` keeps who lives where; a loaded town lets everybody with a lease out first and then in, so the order does not matter. They say so when asked (`home_words`).
- **Who has no car takes the bus to where his day is** (`npc/outings.h ride_to`, 2026-12-27; test in `[outings]`; it was a draw): to the stop he lives by, the one he works by, the shops when he is short of food, his partner's or a friend's stop when he wants company, today's place for his hobby. Where he is already, he stays: by day two spells longer at the most, so that the line keeps its riders; at night he is indoors.
- **A service vehicle that waits on the road is traffic, not a parked one** (2026-12-26): the refuse lorry (`npc/collection.h Truck::parked`) and the fire engine on its way home (`npc/fire_response.h`) carry `kVsParked` only at a bin, at the tip or at home. Flagged as parked at a red light, a lorry was overtaken into the oncoming lane and the lights did not count it.
- **The turn into a bay** (`npc/bay_turn.h`, 2026-12-26; tests `[bayturn]`): chosen once per bay when a car park is set up. The usual curve (from 6 m before the bay) stays where it keeps 30 cm clear of a car on either side; else a quarter circle with a straight end is taken, the one with the most room. The same for backing out. At the race circuit (4.75 m from the aisle to the bays) the usual curve went through the car parked in the bay before, and the same five cars stood there in every rush hour. The log names how many turns were chosen and how many have under 10 cm.
- **Who parks where** (2026-12-27; `npc/bay_pick.h`, `commute.cpp pick_bay`; tests `[baypick]`, `[bayturn]`). Car parks filled like a zebra, one bay full, one empty, and the shopping centre's visitors only ever used the same 40 bays.
  - *The choice*: every driver has a habit (`taste`): 45% want to stand near the door, 37% take the first good bay they come by, 18% like a quiet corner. Then chance, and each car already on its way down an aisle makes it less attractive. Out of 150 cars in 440 bays 76 stand in the quarter nearest the door and 6 in the furthest; the next day nobody has the same bay.
  - *Side by side*: in bays of 2.5 m a car swings out to the far side of the aisle first and then turns in (`bay_turn.h Turn::swing`; not tighter than a car steers). That keeps 20 to 30 cm. A steered car (near a player) can do it when the bay just past it is empty; with a car there it follows its line exactly (`on_its_line`). Vans and pickups want nobody beside them.
  - *Who gives way*: a car backing out returns to its bay along the track it came by (`Car::trail`) and stays there until the other is past, 15 s at most. For somebody on foot who cannot get by it does the same, and so does a car turning in.
  - *People on foot* keep off the ground a turning car needs (`on_ground`), and a car begins its turn when nobody is on it. A driver stays in his seat while a car turns right beside his door.
  - *Two ways that come together* (the hotel's gates): the car behind backs up a metre when the one before it stands against its nose.
  - *Measured*: 200 half hours of a packed car park of 48 bays with a player beside it: 195 without a car standing for longer than 28 s, 68 trips each. In the other five one stood for some minutes. `VIBE_LOG_BAYS=1` prints every row of every car park now and then: `#` taken, `.` free, `-` not in use.
  - The beach guests' own car park (`npc/beach_cars.h`, `npc/site_drive.cpp`) goes by the same director since 2026-12-27.
- **Measuring a rush hour**: `VIBE_NPC_FAST=5` at most. At 10 the cars crash because of the test's own time steps.
- **Rush hour, round two** (2026-12-27; tests `[traffic_centre]`, `[aislewalk]`, `[lead]`, `[onroute]`):
  - *Lights* (`npc/traffic_centre.cpp`): after a protected turn the approach that waited LONGEST comes next, and whoever waits over `kLongWait` (30 s) comes before every queue. The longest green goes by the longest LANE's queue, no longer by both ways added up.
  - *Drivers on foot in a car park* walk along the aisle's edge on their own bay's side, not down its middle; round something standing there they step aside only where they can get to (`walk_on_clear`).
  - *The lead rule* (`commute.cpp step_drive`, `Car::lead`): a lorry that swings wide at a turn stays "ahead" of the car that followed it, so the car does not drive up on its inside. It lets go after 3 s of standing still.
  - *A police car coming back onto the road* is seen by the traffic from its planned way on (`World::course_sees`).
  - The log says every 20 s what a refuse lorry stands behind (`[collection] lorry N stands at ...`).
  With `VIBE_LOG_PLAN=1` the log says what holds whom: "stuck to-" (a commuter that stood over 40 s), "held 12 s at" (a car on a planned way: how far off its way, by what), "[jam] ... has stood 200 s" with what the guard meets half a metre on and what holds that one. One run says little: with the same code the long waits went from 2 to 57. Take three.
- **Cars on a planned way are in the traffic's list** (`build_things`, 2026-12-26): a detour, a police car on a call or on its way to its bay (`cs OnRoute`) is found on the course as the players' cars are, unless it is on a bridge over it. Before, nobody followed them: a bus drove up to a police car turning in the road until the two touched, neither had room, and the queue stood behind them (about every second run; none in three runs after, long waits 7, 2 and 9).
- **Shelter**: in the rain visitors, shoppers and strollers go to the nearest free seat or spot under a roof (`World::Impl::shelter`).
- **A player they do not trust** (`npc/unease.h`): who has a gun aimed at him runs, or ducks when it is right in front of him; a gun that is only carried gets a look and the timid walk off; somebody who is followed for some 14 s turns round and asks, and after 23 s walks off. `VIBE_NO_UNEASE=1` turns it off.
- Saves: `town8` (the goal's numbers); `town1` to `town7` are still read, their people begin anew.
- Tests: `[lives]`, `[outings]`, `[unease]`.
