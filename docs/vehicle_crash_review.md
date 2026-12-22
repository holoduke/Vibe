# Vehicle crash review · 17 December 2026

See the [crash realism roadmap](vehicle_crash_roadmap.md) for the development priorities and validation plan.

## Vehicle contact costs on 22 December 2026

[Panel contact](../src/engine/car_contact_rays.h) packs both cars' sample coordinates once per patch. The release build tests eight rays at a time with AVX2. The scalar path tests the same triangles. Both retain the original divisions, winding rules, sample order and depth tie break. [Rail crossings](../src/engine/car_edge_sweep.h) reuse the swept bounds of the second shell for each edge of the first. Shells with more than 32 nodes enumerate the edges directly. The most rapidly moving corner of a spinning car contributes to the shared time step once per pair, with its speed calculated once per car.

The `[.skinbench]` test ran before and after the change on the same PC. It uses a flat road, a 24 m/s approach and a 120 Hz physics clock. Times are milliseconds per physics tick during contact. The counts matched for both builds.

| Cars | Contact ticks | Prior median | New median | Prior p95 | New p95 |
| --- | ---: | ---: | ---: | ---: | ---: |
| 2 | 77 | 0.439 | 0.418 | 0.645 | 0.949 |
| 4 | 399 | 0.820 | 0.671 | 1.404 | 0.979 |
| 8 | 840 | 1.847 | 1.688 | 2.990 | 2.384 |

These are single runs. Timing varied even for a solo car that never enters the pair solver. The two-car tail worsened on this run. Use the independent scalar and edge enumeration tests for correctness, and repeat under controlled load before treating the timing differences as stable.

An in-game 30 m/s queue impact with a 0.2 m offset logged all four chassis together for 16 contact ticks before capture. The mean group time was 1.39 ms and peak sampled overlap before correction was 37.3 mm. This short run checked the interaction of the off-roader, sports car, saloon and truck. It does not measure rendered mesh overlap.

## Offset impacts and tyre response

For a shallow glancing blow the sliding speed across the bumper reduces friction until the panels fold together. The normal response, wheel contacts and wall squeeze keep their separate calculations. When the contact grid misses, [the swept edge test](../src/engine/car_edge_sweep.h) checks each monotone interval of the signed volume between moving edges. A folded panel can cross a rail twice within one substep. Intersections beyond the ends of the segments are skipped. The fallback runs only for candidate pairs that reach the cage solver.

In a local run at the airfield junction a sports car met a stationary off-roader at 31.6 m/s with 0.83 m lateral offset. The two live cages exchanged impulses over 14 contact ticks. The maximum sampled overlap before correction was 59.5 mm. The final contact tick recorded speeds of 16.00 and 17.14 m/s. Mean physics time during contact was 0.58 ms per tick on the test machine. This excludes rendering and mesh updates.

The four-vehicle run used `VIBE_TEST_CAR_SLAM=240,30,2,0.2` and `VIBE_TEST_PILEUP=truck`. The sports car hit the off-roader, which pushed the saloon into the truck. All four chassis were active over 64 logged contact ticks with 42.2 mm maximum sampled overlap. The group averaged 1.05 ms per tick while the replay tests were running on the same machine.

Use `VIBE_TEST_JEEP_AT=1510,-427.5,-1.570796`, `VIBE_TEST_JEEP=0,0`, `VIBE_TEST_CAR_SLAM=240,34,4,0.83`, `VIBE_NO_NPC=1` and `VIBE_LOG_CRASH4=1` for the offset run. Check `[edgesweep]` for missed crossings, `[crashmotion]` for mirrored impacts and [the vehicle notes](systems/vehicles.md) for tyre load and stability.

## Pedestrian contact

The driven car checks a 25 cm radius around each nearby walker's feet against the physical body boxes. The [sweep](../src/npc/pedestrian_contact.h) uses relative velocity including the rotation at the nearest part of the car. It tests straight sides and rounded corners. A warning can trigger an escape step up to 0.85 s ahead. Direction of view, relative position and a per-person variation affect the response. A hit requires contact within the current step, capped at 50 ms.

A [short push and recovery](../src/game/traffic_step.h) can interrupt a walk. Nearby people and vehicles constrain the available space. The regular walking and running cycles move the legs. Six [upper-body reactions](../src/anim/injury_layer.cpp) combine turns, leaning and balancing gestures. Each can lead with either side and responds differently to a warning and a push. The procedural poses are local. Existing movement snapshots carry the walk or run.

| Closing speed | In-game response |
| --- | --- |
| Below 3.65 m/s (13.1 km/h) | Take a step, stagger or escape. A persistent obstruction brakes the vehicle. |
| 3.65 to 5.5 m/s | Hand the current pose to the jointed body. |
| From 5.5 m/s | A low front can lift the body. Side panels, reversing vehicles and flat fronts give no artificial lift. |
| Through 28 km/h | The car strike itself cannot cause a fatality. Above that the game blends into the existing probability curve over 10 km/h. |

These thresholds are gameplay settings. The [ragdoll](../src/engine/vk_engine/people/ragdoll.cpp) receives the walker's previous velocity plus a share of the impact by part height. A high-speed strike can raise the usual 25 m/s part limit up to 62 m/s. An outside pedestrian never takes a seat attachment. Friction on the collision shell is lower than on the ground, allowing a body to slide off. Ground clearance and the actual trajectory determine whether the body fits beneath a vehicle.

Use `VIBE_TEST_CAR_RUN=540,21,3.35` to test a short approach from 3.35 metres, with the usual 12 m approach when the third argument is omitted. In the 17 December sports car runs the walker caught their balance at 1.94 m/s. A separate hit at 6.8 m/s produced a wounded ambulance case. At 15 m/s the upper body rotated onto the bonnet. At 28.1 m/s the pedestrian fell clear of the car and the pelvis was 14 cm above the road after 0.55 s. The [physics tests](../tests/test_ragdoll_joints.cpp) also cover sliding from a moving bonnet and a prone two-part body beneath a high floor. They do not model a complete wheel run-over. The multiplayer check below exercises two local game processes.

### Police response to pedestrian contact

The [contact rules](../src/npc/pedestrian_contact.h) separate losing balance from calling the police. For a surviving pedestrian the relative closing speed must reach 5.5 m/s and the panel must move towards the walker at 3.65 m/s or more. A recovering walker can fall below either threshold. Medical response and physical contact keep their own rules. A fatal strike always qualifies for a police incident.

The [host](../src/engine/vk_engine/car_hits.cpp) reports a qualifying strike at the pedestrian's position. Only a player driver receives wanted stars. The client sends the panel's inward velocity and the relative closing speed separately. In the 17 December sports car run with `VIBE_TEST_CAR_RUN=540,14,3.35`, the walker fell at 4.6 m/s and got back up without a police dispatch or wanted stars.

### Standing after a fall

A surviving pedestrian struck on foot can return to their interrupted walk. The [NPC world](../src/npc/npc_people.cpp) hides that person while the ragdoll owns the body. A [commuter](../src/npc/commute.cpp) keeps their remaining path to the building or parked car. A fallen person's own [traffic reservation](../src/npc/pedestrian_contact.h) protects them from drivers without blocking them from standing. Other people and vehicles still count.

[Fall decisions](../src/game/fall.h) use the launch speed, peak downward speed of the pelvis or chest, later movement and stable variation by person and impact. Game tuning allows a quick recovery, a slower braced rise, a temporary limp or continued ambulance care. A moving or unsupported body cannot start rising. The person must settle on dry ground with space to stand. If the person remains trapped for 18 seconds the ambulance keeps the case. Fatal impacts never start this sequence.

The [ragdoll hand-off](../src/engine/vk_engine/people/ragdoll.cpp) places the walker at the settled hips and transfers local joint rotations. The [pose layer](../src/anim/injury_layer.cpp) blends into a two-hand push, a side post or a seated push from the back. A sore leg changes the leading foot and adds a weight check. Walking stays paused during the rise. The existing limp cycle then follows distance and eases out over the end of a 10 to 23 second interval. A successful hand-off cancels the ambulance case. The host decides the recovery for remote observers.

Run the `[getup]` cases in both test binaries. With `VIBE_LOG_HITS=1` the game logs impact, ground and clearance checks, landing orientation and the chosen recovery times. Outcome codes 0 through 3 mean walk, brace, limp and aid. Landing codes 0 through 2 mean front, side and back.

In the braking sports car checks on 17 December, a 4.6 m/s closing speed and a 4.94 m/s downward peak produced a 2.37 s braced rise without a limp. With a similar closing speed and a 5.91 m/s downward peak, the person pushed up from one side and limped for 11.68 s. A 6.8 m/s strike led to a 3.29 s rise and a 17.04 s limp. The exact timings vary with the landing and the person.

### Recovery in multiplayer

When the person returns, the [host](../src/npc/npc_people.cpp) assigns a recovery sequence number, a landing orientation, a side, an outcome and a seed. The [16-byte view](../src/server/views.cpp) uses the pedestrian mood byte's high bit and the unused aim bytes on eligible walkers. Cars, seated people, actions and carried items retain their normal encoding. The low time byte runs at 20 Hz. A high byte extends it across longer limps. The receiver adds the age of the record on its playback clock. A person already limping when they enter range joins that phase directly. The first fall still runs locally and can settle in a different position or direction on each computer.

A second bumper contact checks the height and balance of the rising pedestrian. In game tuning, the threshold for tipping over increases from 1.65 m/s while low to 3.65 m/s when fully recovered. The actual closing speed determines impulse and damage. An existing limp retains the same side and restarts its recovery interval if another impact knocks the person down.

For a paired check with [lan_pair.sh](../tools/dev/lan_pair.sh), set `VIBE_TEST_HIDE=1`, `VIBE_LOG_HITS=1` and `H:VIBE_TEST_CAR_HIT=-42500,24`. A negative frame schedules that strike in milliseconds on the session clock. Separate consecutive strikes with a semicolon in the quoted value. In a local host and client run, both recovered person 155 from a side landing with the same left leg affected, 3.21 s to stand and 14.54 s of limping. A second paired run with `'H:VIBE_TEST_CAR_HIT=-42500,24;-46550,8.5'` knocked the same person down mid-rise. Both peers selected a new front recovery lasting 3.00 s and kept the left-side limp. The client received that recovery 0.28 s into the animation. These tests inject impact events on the host.

## Isolated predictions, pileups and bodywork

### Before committing a hit

The [sender](../src/engine/vk_engine/jeep.cpp) raises the normal pose cadence from 30 to 60 Hz when the projected paths of two driven cars pass within eight metres over the next 1.25 seconds. A brake edge or a steering change over 0.045 radians can send immediately. The [predictor](../src/engine/net/net_state.h) responds to measured deceleration on the first braking interval. Rapid countersteering can unwind an arc to straight travel. A new lateral velocity must establish the opposite bend.

### Preserving a second impact

During an unconfirmed driver encounter the [physics world](../src/engine/physics_world.cpp) advances a copy of the local chassis against the same road, with the same input but without the disputed driver. If a third driver enters the group, the copy can collide with that driver's chassis. It records the other impact's impulse, angular response, beam overload, hub bending and contact scars separately. If the second candidate reaches the player first and the two candidates have stayed apart, the trial follows the first actual impact.

On a matching clearance the local simulation switches to the alternative history. Both restored bodies move by the same offset to limit the player's position correction to 20 cm. The old rigid proxy is excluded from chassis contact until the next driver pose refresh. The other driver's network ownership stays intact. A host-confirmed second blow that has no counterpart in the alternative keeps the primary simulation.

The extra history lasts at most 320 ms from activation. A fourth car, ordinary traffic entering the group, a separate world impact or a second disputed clearance leaves the live group in place. The per-driver momentum correction still applies. This cannot rewind two rejected hits or undo effects already published to the world. The finite-mass fallback keeps no extra chassis.

The [three-car regression](../tests/test_car_hits.cpp) compares a two-ended impact after the rear hit is rejected with a separate run containing only the front hit. It checks speed, the relative position of each chassis node, damage and another 18 ticks of motion. It also checks a bystander leaving, reversed arrival order, a fourth driver, expiry and a new collision after a fresh pose.

With `VIBE_LOG_CRASH4=1`, the three-driver case recorded 16 chassis steps on the development PC. The upper median was 0.906 ms and the slowest step took 1.175 ms. This includes the live group and the alternative pair. It excludes the separate reference world, rendering and networking. This short measurement cannot predict a full frame time in traffic.

### Timing and recovery under load

An early brake or steering packet can leave only one physics tick (8.33 ms) between samples. The receiver now accepts gaps from 7.5 ms. On synthetic straight-line acceleration and braking with 55 ms of delay, up to 14 ms of additional jitter and 8% packet loss, the 966 one-tick intervals averaged 1.32 mm error and peaked at 2.20 mm. These samples exclude clock skew, shifts and collisions.

A second road run exposed a frame stall. The client joined late during compilation, so screenshots overlapped the measurement windows. One 237 ms frame during recovery showed the sports car 3.16 m too far ahead. Both game loops could simulate only six ticks (50 ms) of that time. The receiver now drops excess extrapolation after a hitch above 100 ms if the last packet predates the pause. It waits for fresh data before starting another moving-driver collision. The regression reproduces the gap at 18 m/s and checks a 90 cm advance, contact gating, resumption and a control where the remote car continued sending. Asymmetric stalls and missing packets can still cause disagreement.

### Contact and appearance

- A [tyre](../src/engine/car_tyre_contact.h) exposed by crushed rails can load the underside or top of another car as well as a sill or end panel. A wheel uses one deepest contact across adjoining triangles.
- [End contact](../src/engine/cage_car.cpp) gives a heavy rear guard a short initial stroke based on the rail section. The line of action on a wall-backed car follows sill height, including the transferred moments for network replay. An offset frontal impact spreads excess compression across both chassis by mass without adding separating speed. The Jeep versus van at 0.65 m offset measured 9.1 cm peak depth. At 100 km/h the saloon's rear wheels lifted 20.5 cm with a wall behind the target and stayed down with the target free. The sports car measured 21.7 cm and zero in the same comparison.
- A yielded pillar loses more strength when the vehicle is inverted, within the model's compression stops. A failed engine cradle allows more travel along the rails than across them. Exposed arms follow the deformed hub. The visible engine bay uses replicated crossmember compression as an approximation of settled movement.
- [Sheet folds](../src/engine/car_sheet.h) depend on axial and transverse strain. Torn edges peel at varying angles. A panel hanging from its final bracket accumulates [hinge wear](../src/engine/car_flap.h) when the hinge swings under load. Only the owner commits the break. Prepared cuts and the existing detachable meshes still determine where pieces can tear.

### Verification and costs

Run `[fleetmesh]` with `HIT_MESH_DIR` set to an existing output directory to write the full triangle dumps and an offline [comparison page](../tools/dev/crash_compare.html) as `index.html`. The [projection](../tests/crash_compare.h) compares visible surfaces in a fixed view before and after a 100 km/h wall impact. A change in the first visible surface may include movement of the whole body relative to the cage frame. The percentage is image coverage, not a damage rating. The test examined every triangle in 21 base meshes and five equipment variants. All had finite vertices. No tested edge originally longer than 5 cm stretched to twice its original length. The largest observed factor was 1.78. Internal hardware, split seams, debris and paint need separate in-game inspection.

The [admission controller](../src/engine/crash_budget.h) tracks smoothed and peak step cost. It reserves four places, adds at most one place per tick up to eight, and retains active participants even on an expensive frame. The following offline stress test deliberately ran all groups in sequence on the same thread for 240 ticks. These are aggregate costs on this PC during development and exclude rendering, traffic and networking.

| Cars | Independent queues | Loaded adjacent contacts | Maximum depth | Aggregate p95 per tick |
| ---: | ---: | ---: | ---: | ---: |
| 10 | 2 | 8 / 8 | 3.67 cm | 3.29 ms |
| 20 | 4 | 16 / 16 | 3.78 cm | 7.53 ms |
| 30 | 5 | 25 / 25 | 4.17 cm | 9.64 ms |

Use `[.trafficstress]` for these physical queues. All stayed in order with peak energy below the initial value and no reset. Thirty simultaneous full chassis would exceed an 8.33 ms tick in this test. Normal play simulates only a nearby group in full. Separately, `[authority]` exercises single chains of 10, 20 and 30 synthetic drivers, with delays up to 250 ms, jitter and up to 20% unreliable loss. All 36 combinations gave one host decision per adjacent pair across 684 expected impacts. These are simulated packet streams.

## Multiplayer crash decisions

The [host](../src/engine/net/crash_sync.h) keeps at most 24 accepted poses per active driver, up to the session limit. It sorts bounds covering recent motion on the X axis and rejects pairs separated on Z. Only nearby pairs need a contact history. A capacity test feeds 240 synthetic drivers, with just the final two approaching each other. Only one pair enters the detailed check. This exercises the validator separately from network and rendering capacity.

For each candidate the host walks shared time intervals and tests [oriented body boxes](../src/engine/net/crash_volume.h) on the face axes of both boxes and the nine possible edge cross products. Translation at a fixed orientation uses a continuous interval test. Turns use up to 16 smaller intervals with changing projected radii. A car on its side now occupies a different footprint and height. These boxes approximate the outer shape, so the host can still misjudge a severely crushed body or a fast rotation. It solves a ground-plane impulse at the estimated contact point. Motion updates are still owned by each driver. Only the host can send the reliable 69-byte decision. It identifies both cars and both drivers and includes a contact time, energy, angular response and a single ground-plane impulse with opposite signs for the two cars. Close passes can produce a clearance. Only the two drivers need clearances. The host also sends impacts to nearby spectators. Stale and duplicate decisions are ignored. A delayed or incorrect pose stream limits the quality of this check.

When contact is imminent the [collision group](../src/engine/physics_world.cpp) can include temporary copies of other drivers' deformable chassis. The local solver reads each copy's existing crush, missing wheels, suspension damage and angular motion on all three axes. It adds the separate moments of the contact forces on each car, including tyres and panels. An offset hit can impart yaw even if two opposing impulses cancel out. Wheel strikes, friction, interlocked panels, height differences, progressive beam failure and contact with other members use the same group solve as traffic. A temporary copy cannot claim ownership or publish a push for its driver. It expires after 320 ms at most, or earlier on an ownership change, teleport or corrected approach. The group has room for up to eight bodies and uses the existing measured time budget. Distant players have no second chassis. If capacity runs out, a finite-mass contact proxy is still available. Setting `VIBE_SOFT_PAIR=0` disables the new full partner solve too.

The [movement correction](../src/engine/car_reconcile.h) records the signed impulse including tangential force. It replays the difference between the recorded and confirmed planar speed and yaw increments over fixed steps. This leaves the other increments in the original trajectory, including steering, other impacts and ground response. Only the residual reaches the local car and each correction is rate limited. A correction can shift the trajectory by up to 20 cm. This bounded movement replay applies outside the limited trial described above. It cannot rewind the world or undo committed damage. The host footprint cannot reproduce the exact forces on a folded chassis. A repeated collision within 320 ms may share the previous decision.

A driven car approaching another driver or in an active group normally sends up to 60 poses per second. New breakage sends damage immediately and during active damage the [owner](../src/engine/vk_engine/car_damage.cpp) can send changed shapes every 100 ms. A detached wheel or panel receives the owner's [release transform](../src/engine/net/car_release.h), linear velocity and spin. The local physics engine controls subsequent bounces. Glass uses the same random sequence per car and pane. The shared contact point and energy drive a burst of sparks. New viewers receive the persistent damage state and can miss the original burst or debris flight.

Run `[authority]` for the network and vehicle tests. The synthetic timing grid includes 11 delay settings from 0 to 250 ms, packet loss at 0, 5, 10 and 20 percent, and arrival jitter. All 88 impact cases yielded one decision, and all 132 non-contact paths yielded none. The ordered `[.crashlab]` run also sends packed snapshots of the actual cage simulation to the host validator at 30 Hz. At 252 km/h closing speed, all 441 pairings produced one impact decision, with worst solver penetration 8.30 cm and maximum energy ratio 0.99960. Screen agreement between two machines requires a separate measurement.

The 17 December `[.skinbench]` replay measured CPU time for 840 solver ticks per group size on this development PC. A 120 Hz tick spans 8.33 ms. The figures exclude rendering, network handling, scene integration and the alternative histories.

| Active cars | Mean (ms) | 95th percentile (ms) | 99th percentile (ms) |
| ---: | ---: | ---: | ---: |
| 1 | 0.131 | 0.160 | 0.170 |
| 2 | 0.397 | 0.771 | 0.913 |
| 4 | 0.844 | 1.222 | 1.859 |
| 8 | 1.272 | 1.777 | 2.186 |

### Position and rotation during a crash

The [sender](../src/engine/vk_engine/jeep.cpp) uses the body, velocities and wheel transforms at one physics tick. Local drawing can interpolate adjacent poses independently. A [receiver](../src/engine/net/net_state.h) predicts and smooths the centre of mass, then subtracts the rotated offset to recover the origin of the rendered model. This keeps a rotating chassis from orbiting its pivot. The normal packet layout stays the same.

The solver can move the two bodies apart without adding speed. For 1.8 seconds after a sharp velocity change, the receiver checks recent displacement against integrated velocity over at least 45 ms. It looks back roughly 115 ms and requires supporting displacement in addition to the largest pulse on each axis. A single 4 cm shift in one tick cannot create apparent ongoing sliding. It discards large discontinuities and bounds inferred movement to 0.8 m/s on each axis for at most 100 ms of projection. This affects the displayed position and the position used by proximity checks. It does not change the driver's reported momentum. A teleport or a new driver clears the estimate.

### Two-player road test after the changes

Each row records a development run with a host and client on the same PC. The sports car started 34 m behind the Jeep. Both processes delayed outbound traffic by 55 ms and simulated 8% packet loss on unreliable messages. The measurements compare the position the receiver displayed with the owner's logged body origin on the same steady clock. They measure disagreement between players, separately from penetration between physical bodies.

All values are in centimetres. Paired values show the sports car first and the Jeep second. Approach starts when the sports car exceeds 2 m/s. The Jeep is stationary then. Impact starts at peak approach speed and lasts 350 ms. Recovery runs from 350 ms to 1.5 s. Peak includes all three phases and both vehicles.

| Build | Mean approach | Mean impact | Mean recovery | Peak |
| --- | ---: | ---: | ---: | ---: |
| Tick alignment | 2.53 | 8.28 / 8.49 | 6.50 / 6.97 | 16.44 |
| Recovery correction | 1.55 | 7.24 / 8.07 | 3.64 / 4.79 | 17.60 |
| 3D contact check | 4.25 | 9.53 / 10.22 | 4.82 / 5.27 | 21.01 |
| Clock adjustment | 2.59 | 6.33 / 8.24 | 4.23 / 3.65 | 18.30 |
| Early updates | 2.54 | 4.79 / 6.80 | 5.37 / 4.89 | 14.24 |
| Short intervals · delayed start | 2.81 | 6.17 / 8.42 | 10.75 / 4.98 | 316.05 |
| Stall protection | 3.37 | 7.82 / 7.84 | 5.85 / 5.64 | 16.09 |
| Faster clock calibration | 1.15 | 6.07 / 6.50 | 3.43 / 3.73 | 15.84 |
| Shared build repeat | 2.34 | 5.87 / 7.39 | 4.03 / 3.69 | 16.07 |
| Target | 2 | 10 / 10 | 5 / 5 | 20 |

The last two runs reached 83.8 km/h. Each produced one host-confirmed impact, followed by a zero-impulse clearance. Both players accepted the same impact sequence at 91 and 169 ms in the first run, then at 122 and 184 ms in the repeat. Mean approach error exceeded the target by 0.34 cm in the repeat. Both runs met the impact, recovery and peak targets. These two-player runs do not test simultaneous decisions from three independent computers.

In the clock adjustment run the sports car reached 83.6 km/h. The host confirmed one impact at 22.90 m/s closing speed. Both drivers accepted the same sequence, 84 and 149 ms after estimated contact. A later clearance carried zero impulse. There were 259 paired approach frames, 25 and 18 during impact, then 80 and 84 in recovery. The largest approach error was 18.05 cm with an update age of 154 ms, about 230 ms before peak speed. Mean approach error still exceeded the target.

The stall protection build reached 83.6 km/h. Both drivers accepted the same host-confirmed impact once at 22.86 m/s closing speed, at 108 and 164 ms. The sports car supplied 258 comparable approach samples. Impact had 25 and 19 paired observations, then recovery had 80 and 85. The impact means and maximum were within target. The approach and recovery means remained above target. That run avoided screenshots during the crash. The 237 ms hitch is covered separately by a deterministic regression. An additional cold-start attempt ended before the cars met and has no timing result.

The earlier recovery run met all four thresholds, while the next run missed several. Frame pacing, lost updates and unequal queue delays can change the result. Single runs cannot isolate the effect of one change or establish accuracy on independent PCs over a real network. The local comparison viewer in `build/trshot/multiplayerReview.html` includes the earlier baseline, telemetry and screenshots. Capture requests avoid the expected impact time. In the late-start case this affected the approach and recovery.

### Earlier two-player road test

The 17 December shared build ran a Jeep and sports car in separate processes on the same PC. Both had 55 ms of added one-way delay and 8% simulated loss for unreliable packets. The sports car reached 83.8 km/h. The host validated one impact at 22.63 m/s closing speed. The two solvers accepted the same sequence, 105 and 167 ms after the estimated contact time. The owner and receiver both reported the front bumper and both front fenders separating.

| Vehicle observed | Mean error during approach | Mean over first 350 ms | Peak over first 350 ms | Mean over next 1.15 s | Peak over next 1.15 s |
| --- | ---: | ---: | ---: | ---: | ---: |
| Sports car on host | 2.5 cm | 7.1 cm | 20.8 cm | 7.4 cm | 16.6 cm |
| Jeep on client | Stationary | 11.2 cm | 15.9 cm | 5.9 cm | 12.1 cm |

These are distances between the reported body origin in the two processes, measured against the sender's motion at the same instant, interpolating across gaps up to 100 ms. The logger omits speeds below 0.5 m/s. The run yielded 258 paired sports car approach samples, 24 and 18 impact samples, then 80 and 84 recovery samples. This earlier run missed at least one threshold in each phase. Packet loss and frame times vary. This evidence covers a rear impact on one PC, without independent clocks, routers or asymmetric real-world links.

Taking a screenshot in both processes during an earlier impact stalled their main loops for roughly 250 ms and caused a missed host decision. The host now retains enough history to check these gaps retrospectively. The automated test covers a 325 ms gap and a teleport. For the timing run, screenshots were kept outside the contact window. The [visual correction](../src/engine/car_crash.h) projects the solver's last position to the current frame and fades its influence when the peer sends the first 85 ms of recovery.

## Predicting other drivers

The [receiver](../src/engine/net/net_state.h) estimates speed change and travel direction when two consecutive updates share at least two grounded wheels. Yaw and steering refine a developing turn when the body and path agree. A spin by itself cannot steer the car into another lane. In flight, consistent downward acceleration can continue briefly. An impact, a teleport or a new driver clears the estimate. The pose packet format remains unchanged. Irregular delivery reduces the weight of predicted yaw acceleration.

The [car clock](../src/engine/net/car_clock.h) measures a round trip through both application queues. The client sends a 5-byte time probe and the host echoes it with a timestamp in a 9-byte reply. The initial interval is 350 ms. After the first response, probes follow at varying intervals of 145 to 187 ms until the client has 32 samples, then once per second. A probe can remain in flight for up to 500 ms. For each direction the receiver averages the fastest one, two or three observations as the window fills. Half the difference gives the estimated offset. The client keeps fractional send times and falls back to the session clock after five seconds without a response. Unequal path delays can still bias the estimate. The local driver timestamps the latest physics tick, excluding startup stalls that can no longer be simulated.

The receiver projects motion for up to 180 ms, then coasts. A car already braking can continue slowing for 250 ms, down to a stop. The displayed pose and initial contact pose share up to 6 cm of horizontal smoothing while the prediction is current. This limits the contribution of smoothing alone. Clock error, missed inputs and a collision yet to arrive can produce a larger error.

The [vehicle update](../src/engine/vk_engine/jeep.cpp) leaves moving drivers visible but excludes them from new contact when the newest update or its receipt is more than 250 ms old. An active solver can finish an impulse that already started. With real endpoints on both sides, the host can retrospectively check a gap up to 500 ms unless a teleport, driver change or implausible jump invalidates it. Stationary cars remain solid. When the full group is unavailable, close approaches use the [local solver](../src/engine/physics_world.cpp) with the other car's mass and motion. It predicts the other driver's share of a collision for 80 to 230 ms depending on packet age. Corrections can cancel a predicted approach. Once momentum transfers, the solver keeps the response through the 250 ms prediction window so that a late update describing the same hit cannot immediately trigger it again. A teleport, ownership change or stale state still clears it. For up to 250 ms, when the received state is still extrapolating through a confirmed hit, drawing can also follow the predicted change in motion along the impact direction. This ends when the speeds agree. If a long frame skips over a bumper, the [collision sweep](../src/engine/car_crash.h) checks the previous relative position against both vehicles' axes and places the contact body just inside the first face reached. It rejects a sweep across a lane when the displacement disagrees with the reported travel. It can also back up a deeply intersecting body along its approach. This adjustment is local to contact and can briefly differ from the displayed position. After a confirmed impact another update may still place both cars inside each other. During the first 150 ms, allow time for the response from the other driver to arrive. For another 400 ms, overlap beyond the first 32 cm of correction can remove residual closing speed in proportion to the two masses. The centre adjustment is independent of velocity and bounded to 6.5 cm per update. It is skipped when the player has other fully simulated partners. The sustained-contact regression keeps the incoming car on the throttle for 200 physics ticks. This proxy remains the fallback when the collision group is full.

Run `[prediction]` for the [network tests](../tests/test_netint.cpp) and [physical contacts](../tests/test_car_hits.cpp). The synthetic braking test sends 30 updates per second, drops every fifth, adds up to 16 ms of jitter and probes both a 4 cm gap and a 6 cm overlap. Mean longitudinal error in centimetres over 191 samples at each delay was as follows.

| Delay | Constant speed | Predicted braking |
| --- | ---: | ---: |
| 50 ms | 3.48 | 0.04 |
| 100 ms | 8.72 | 0.07 |
| 160 ms | 18.39 | 0.12 |

These measurements use a steady 10 m/s² deceleration after the brake input has arrived. A sudden change of input is unknowable until its first update. The physics cases exercise an incoming car at 20 m/s, a clear adjacent lane, a position correction and the return to local ownership.

The earlier 17 December two-process test using the finite-mass proxy had 55 ms of added delay in each direction and 8% simulated loss on unreliable packets. A sports car reached 83.8 km/h on approach. Both drivers registered the impact. Mean position error on approach was 3.2 cm across 259 paired frames. The table compares each receiver's position with the other process's logged position on the same PC. The two windows start at peak approach speed and end 350 ms and 1.5 s later respectively. Traces exclude gaps above 100 ms and speeds below the logging threshold of 0.5 m/s. Results can vary with timing and packet loss.

| Observation | Impact mean | Impact peak | Recovery mean | Recovery peak |
| --- | ---: | ---: | ---: | ---: |
| Sports car on host | 23.3 cm | 50.2 cm | 13.8 cm | 51.3 cm |
| Jeep on client | 24.6 cm | 43.9 cm | 14.5 cm | 60.3 cm |

To repeat the two-driver approach, run the [LAN pair harness](../tools/dev/lan_pair.sh) with both seats free. The first player holds the Jeep on the road. The second player approaches in the sports car and keeps accelerating briefly after contact. Both logs should contain the same `[netcrash]` hit and `[peercage]` contacts when using a full chassis. The [trace comparison](../tools/dev/car_truth.pl) takes the client log first for the sports car and the host log first for the Jeep.

```bash
bash tools/dev/lan_pair.sh driverCheck 17000,21000,29000,30600,32000,35000,38500,42000,45000 \
  FREE=h FREE=c VIBE_TEST_HIDE=1 VIBE_NO_NPC=1 VIBE_NET_LAG=55 VIBE_NET_LOSS=8 \
  VIBE_LOG_CAR_TRUTH=1 VIBE_LOG_CRASH4=1 VIBE_TEST_JEEP=0,0 \
  H:VIBE_TEST_JEEP_AT=road,11034 C:VIBE_TEST_CAR=1 C:VIBE_TEST_JEEP_AT=road,11000 \
  'C:VIBE_TEST_KEYS=0:-;5:W;9.5:H;11.0:-'
```

## Repeat impacts and multiplayer wheel damage

The [corner model](../src/engine/car_corner.h) groups contacts until the joint has had 140 ms without another closing blow. Each impact loads the travel left at its start. Holding a wheel against another car cannot repeatedly apply the peak. A crosswise hit can redirect a bent mount. An opposing hit can weaken it further without straightening the joint. The [kerb solver](../src/engine/cage_car.cpp) feeds a fraction of the work dissipated in the initial lateral stop into the same model. The continuing force holding the wheel at the kerb adds no further damage.

The [damage packet](../src/engine/car_damage.cpp) uses format 6 for intact and detached wheels. Format 7 appends a mask, two bytes for strength and peak arm damage on affected wheels and three signed 16-bit components per bent mount. Four damaged wheels add at most 33 bytes. Formats 2 through 6 remain readable and clear stale mount data. A build that only reads through format 6 ignores an entire format 7 snapshot, so all players should update together. Marks also carry the local shortening of crushed sheet metal in a previously unused byte. The decoder bounds the shortening to 140 mm.

[Remote wheel placement](../src/engine/rolling_tyre.h) uses the tread height in the motion packet. This keeps the same contact patch when a tyre collapses. The wheel follows both its own bend and the nearby rail displacement reconstructed from the stored cage. The arm retains its peak deformation when the frame springs back. The same horizontal shift is used for ordinary traffic. A new motion or damage packet rebuilds the wheel from the last travel sample, including after a repair. Temporary pressure changes, heat, wheel vibration and steering-link oscillations stay in the local solver. Their motion between snapshots can differ between machines.

During the initial claim on a struck car, its motion goes out at the driving rate of 30 updates per second even through a zero crossing in linear speed. Rotation and sliding keep that rate active. A joining player gets a damage refresh after 1.25 seconds to cover cars registered after the first packet. Repeated damage packets skip the mesh upload when the cage, marks and panel tear states are unchanged.

The [remote car buffer](../src/engine/net/net_state.h) normally smooths a received position over 100 ms. When fresh samples show a change of more than 2 m/s and 40 m/s², the old motion may carry a car into its collision partner. Only the part of the correction opposing the new impulse is then limited to 40 mm during extrapolation. This limits the smoothing correction after an update arrives. Network delay and motion prediction can still make the cars appear closer on a client.

[Regression tests](../tests/test_car_hits.cpp) exercise repeat blows at 12 to 96 substeps, lateral kerb impacts at 3, 10 and 18 m/s and a 25 mm road lip. The [packet tests](../tests/test_car_damage.cpp) cover a fully marked wreck with four bad wheels, old and truncated packets, repair, detachment, and a collapsed suspension pickup.

With all 21 bodies and five equipment variants driven into a wall at 100 km/h, the largest horizontal wheel position error after transmission was 2.7 mm on the broadcast van. The utility van improved from 25.3 mm using the rebounded frame alone to 1.4 mm with peak arm damage. The regression limit is 6 mm per wheel. This comparison uses the same simulation instant. It excludes network delay, the vertical travel sample and interpolation between updates.

## Direct strikes on wheels

The [corner model](../src/engine/car_corner.h) accumulates normal work from an exposed wheel striking another tyre or a body panel. The work is scaled to the static load and rolling radius of the struck wheel. The input dies away over a short interval. A gentle push at 2 m/s or less and friction from wheelspin alone contribute no bending. The [contact law](../src/engine/car_response.h) increases the force limit as the sidewall bottoms against the rim, while limiting the normal impulse to the amount needed to stop closing. A tyre against sheet metal can excite the local elastic response as well as leave a dent.

Each wheel can acquire a permanent horizontal offset. The direction of loading affects alignment, steering link, brake, rim, spring and damper damage. Vertical loading goes through suspension travel. The [physics world](../src/engine/physics_world.cpp) delivers both cars' wheel damage independently of the strongest body contact. [Traffic placement](../src/engine/vk_engine/jeep.cpp) uses the same offset after a vehicle returns to ordinary traffic and restores it on the next activation. Repair clears the stored bends. The [network update](#repeat-impacts-and-multiplayer-wheel-damage) also carries the permanent bend and remaining wheel strength.

The [wheel tests](../tests/test_car_hits.cpp) use a deliberately exposed wheel to isolate a strike from body contact. At 18 m/s the front hub moved back about 64 mm. Mirrored setups agreed within 0.5 mm. Other checks cover sidewall compression, loads split over 12 to 96 substeps, repeated damage updates, repair and transfer from a moving vehicle's front left wheel to a stationary vehicle's rear left wheel. In the 441 standard frontal pairings, direct tyre impacts displaced nine hubs by more than 5 mm across three pairings. These counts exclude movement caused by folding body rails.

Two `[.skinbench]` runs of the updated main build averaged 1.26 and 1.28 ms per eight-car tick. Their 95th percentiles were 1.82 and 1.81 ms. Two-car contact averaged 0.28 ms. These measurements cover the physics solver only.

For the stopped shuttle test, use `VIBE_TEST_JEEP=0,0 VIBE_TEST_JEEP_AT=1516,-466 VIBE_TEST_CRASH=600,9,130 VIBE_TEST_JEEP_ORBIT=1.53,-.19,7.7,0,1 VIBE_SHOT_SEQ=8,8 VIBE_LOG_CRASH4=1 VIBE_LOG_CAR_DAMAGE=1` with 758 frames. The 130 km/h approach produced a peak chassis overlap of 4.72 cm and the shuttle moved 1.86 m in the first 0.75 s. Both front wings separated. The recorded maximum displacement of a rendered vertex was 59 cm on the Jeep and 23 cm on the bus.

## Exposed tyres and changing pileups

On 17 December the [contact solver](../src/engine/cage_car.cpp) began matching the two ends of each contact by vehicle identity. Each end stores its own material anchor. A change in the order of the active cars preserves the contact. Replacing a partner, teleporting it or advancing it alone invalidates the old pair. Distant traffic keeps its normal simulation and the limit of eight active crash vehicles still applies.

A [tyre](../src/engine/car_tyre_contact.h) can meet an opposing sill, door or end panel before its own body reaches it. The solver uses the deformed triangles and the wheel's current steering, alignment and rolling radius. An exposed wheel loads its two mounts and three points on the other car. Friction includes both wheels' rotational inertia when the treads meet. A share of the normal work can leave a local dent. The load passes back to the frame as the clearance to the sill runs out. Detached wheels leave this calculation. The check for nearby vehicles includes attached tyres even in a large pileup.

When one vehicle is compressed against a fixed obstacle, the contact grid increases from 15 to 35 samples to follow the fold in the bonnet. The [wall test](../tests/test_car_hits.cpp) at 150 km/h measured 5.9 cm of peak overlap against a saloon and 9.0 cm against a sports car. The rear wheels of the striking vehicle rose 0.79 m and 0.94 m respectively. Both unblocked runs stayed under 5 cm of rear lift.

The moving shuttle test covers 24 side impacts at 30 and 120 Hz, varying the side of approach, the bus direction and the contact point. Peak chassis overlap was 6.43 cm. The striker remained on the approach side in every run.

A 96 km/h side strike on the stopped 12.5 t route bus exposed a rendering error. Refined bodywork can contain enough indices for old detail ranges to fit inside the new geometry. [Mesh replacement and restoration](../src/engine/vk_engine/car_damage.cpp) now switch the detail ranges with the buffers and reset the cross-fade. In the repeated run, the bus retained its roof and sides through the mesh swap. Peak structural overlap was 9.02 cm. The simulated bus moved 26 cm in 0.75 s. To reproduce, enable traffic and use `VIBE_TEST_JEEP=0,0 VIBE_TEST_JEEP_AT=1516,-466 VIBE_TEST_CRASH=600,8,96 VIBE_SHOT_SEQ=8,8 VIBE_LOG_CRASH4=1 VIBE_LOG_CAR_DAMAGE=1` with 758 frames in the test runner. Inspect the fifth and sixth captures as the damaged meshes load.

The [replay matrix](../tools/dev/crash_lab.html) uses a 10 cm offset and 252 km/h closing speed. All 441 ordered pairings of 21 vehicles passed with peak chassis overlap of 8.30 cm between the sports car and the roller and no energy increase above the starting total. Run `[.crashlab]` from the repository root to regenerate `build/trshot/crashlab.html`. The replay displays the structural cage and sheet loading. It does not measure overlap of every rendered triangle. Tyres are finite contact surfaces with a rounded shoulder, and suspension motion is coupled to the chassis through the mounts.

In two runs of `[.skinbench]` on a Ryzen 7 9800X3D, the eight-car group averaged 1.29 and 1.49 ms per tick. The preceding build averaged 1.44 and 1.30 ms on the same core. Two-car contact averaged 0.28 ms in both new runs. These are solver times with other work on the machine. They exclude rendering, traffic and game logic.

## Shuttle collisions and crash motion, 16 December

The route and airport shuttles use the truck appearance byte. The [traffic pool](../src/npc/car_pool.h) reads the bus flag and counts hidden buses when assigning a renderer slot. A visible bus in range gets its own reusable chassis even when every ordinary traffic model is busy. [Vehicle placement](../src/engine/vk_engine/jeep.cpp) copies the animated bus's road transform until contact, then switches to the damageable mesh. The usual proximity checks and limit of eight active crash vehicles still apply. The extra bus appended only for story scenes stays outside the traffic pool.

The [airport shuttle](../src/npc/npc.cpp) hands its current velocity to the normal traffic slide when struck. Its timetable resumes after it has stopped and spent two seconds with no player within 200 m. This avoids a scripted reset while the player is against it.

The [contact solver](../src/engine/cage_car.cpp) samples the local outline in an offset hit and shares the load across nearby supports. It remembers the choice through short gaps between dented panels, until the broad outlines separate. Selecting a fresh outer surface while compressed caused a second jolt in a four-car pileup. On release the [tilt handoff](../src/engine/car_tilt_pose.h) keeps a side or roof landing at its actual height and blends an upright car back to its road suspension over 0.22 seconds.

- `[carpool]` exercises the route fleet, hidden and stopped buses, the airport shuttle's displacement and return to service, and reassignment of a parked model.
- `[busimpact]` covers 24 saloon impacts on both sides at the centre and 4 m forward or aft, at 18 and 45 m/s, with 30 and 120 Hz updates. Largest solver overlap was 7.19 cm. The saloon stayed on the approach side in every run.
- `[crashmotion]` covers 70 aligned and mirrored offset impacts. Peak overlap fell from 70.91 cm to 7.63 cm. Two saloons meeting head-on at a 1.65 m offset turned the striking car about 31 degrees by 0.4 seconds. A centred hit turned it less than 0.1 degrees. These figures measure the simulated chassis. Rendered panels may differ.
- In a solo test drive, `VIBE_TEST_CRASH=1333,8,96` aims at the nearest shuttle within 700 m from its side. Mode 9 approaches its front. Leave traffic enabled and inspect the `[cars] track` and `VIBE_LOG_CRASH7=1` lines for the two trajectories.

## Vehicle physics cost, 16 December

The opt-in `[skinbench]` case in [test_car_hits.cpp](../tests/test_car_hits.cpp) measures the CPU time spent advancing active vehicles on a flat test road. The saloons start 10 cm apart. The first is moving at 24 m/s. One second of warm-up is excluded, followed by seven runs of 120 ticks each. The single car is driving freely. For multiple cars the table uses only ticks with at least one adjacent pair in contact. The 120 Hz tick interval is 8.33 ms.

| Cars | Contact ticks | Prior p95 in ms | With vibration p95 in ms | With vibration median in ms |
| --- | ---: | ---: | ---: | ---: |
| 1 | 0 | 0.113 | 0.098 | 0.097 |
| 2 | 203 | 0.314 | 0.298 | 0.261 |
| 4 | 679 | 1.216 | 1.214 | 0.875 |
| 8 | 840 | 1.772 | 1.781 | 1.224 |

Both runs used Release binaries in this workspace. Other dependencies were updated between builds. Differences this small can be normal timing noise. A run covers the chassis, wheel and contact solvers. It excludes traffic decisions, world queries in the real map, rendering, sound and the damage mesh worker. Eight active vehicles are a stress scenario, as the live game admits additional partners according to its measured physics cost.

In a separate game run at 70 m/s with a Jeep and sports car, 12 logged contact ticks averaged 0.528 ms with a maximum of 0.870 ms in the vehicle solver. The peak contact depth was 50.2 mm. With internal vibration the ordered matrix reached 82.3 mm and the 63 extreme cases reached 87.7 mm. All 69 regression cases passed.

## Local sheet contact, 16 December

The [contact grid](../src/engine/car_skin.h) follows the material coordinates of each real triangle hit. The strip over the roof and sides uses the same 551 locations as the visual sheet on an eight-station chassis. Two 9 by 6 grids cover the front and back. The underside and auxiliary load-bearing rails retain their existing response. Storage is allocated on first load, about 2.6 kB of depth data for a standard car. Each loaded location has one internal degree of freedom along the sheet normal. The cage carries the combined centre of mass. The split assigns four percent of the vehicle mass to the skin and the remainder to its backing, using their reduced mass for internal vibration. No mass is added. Only locations with motion and neighbours they excite are integrated. The normal displacement feeds back into the shallow contact response. The collision geometry remains the underlying triangles and rails.

For a normal impulse J, relative closing speed v and effective inverse mass w, the solver estimates energy lost as J times (v minus half wJ). A direct surface hit can use up to 15 percent of that work per skin. A longitudinal guard contact instead transfers up to 5 percent per skin to the fascia beside the mount. This covers dissimilar bumper heights even when the guard takes all the load. Four neighbouring locations share it by interpolation weight. Yield resistance rises with compression and the stroke tapers near frame welds. This is a reduced model with estimated material properties. The local limits are 9 mm at the ends and 18 mm across the sides and roof. The structural cage can deform much farther.

A further 0.07 percent of normal work per side can excite a local vibration while the metal yields. An implicit damped spring returns it toward its permanent set. Neighbouring points exchange velocity through damping. Internal kinetic and spring energy are included in the car energy checks. The grid sleeps below 40 micrometres and 5 mm/s. No extra mesh uploads are scheduled for the vibration.

The [pair solver](../src/engine/cage_car.cpp) samples the existing recess before calculating contact damping, retaining the hard stop. Aligned rear bumper contacts and trapped vehicles already have a separate compression response. On those contacts the skin still records work without increasing travel. The physical grid persists while the cage is active. Restoring a saved shape or rebuilding a traffic proxy resets its local compliance history. The [damage state](../src/engine/car_damage.cpp) preserves a bounded selection of visible depressions through the existing damage format. Six spatially distinct samples per body can cross into a render update. New shallow marks use only the first half of the 24 mark budget.

The matrix requires both vehicles to record measurable sheet compression in each frontal trial. The [viewer](../tools/dev/crash_lab.html) stores changes in whole millimetres at 25 ms intervals. Select *Deuken* to see their positions on the moving frame. Warmer dots indicate deeper local impressions. The indicated maxima exclude the main structural crush and secondary folds. The [skinwork tests](../tests/test_car_hits.cpp) exercise continuity at the roof seam, work partitioning, unloading, saturation, repeated mesh updates and reset after an actual side impact.

With local contact enabled, all 441 ordered pairs recorded sheet compression on both vehicles. Peak overlap changed from 87.5 to 81.1 mm in the matrix and from 70.8 to 88.3 mm in the extreme series. The latter peak occurred with the ambulance at 95 m/s. The pinned saloon reached 96 mm at 150 km/h. The live Jeep and sports car capture at 70 m/s measured 50.4 mm. The baseline below predates local sheet contact.

## Ordered fleet tests, 16 December

Run `build/tests/vibe_tests.exe "[crashlab]"` from the repository root after building the tests. Open `build/trshot/crashlab.html` locally. The [viewer](../tools/dev/crash_lab.html) is embedded in the capture. Each row selects a vehicle moving at 42 m/s, each column a vehicle moving towards it at 28 m/s. The lateral offset is 10 cm. The [test](../tests/test_car_hits.cpp) simulates 0.7 seconds at 120 Hz and records both structural cages every 25 ms. Peak depth and energy include the intervening physics ticks. Replay cameras track the pair. Playback shows the chassis, so use a separate game capture to assess panel release, particles and paint.

The first run exceeded 10 cm of overlap in 17 of 441 ordered pairs. The worst was 27 cm. [Contact resolution](../src/engine/cage_car.cpp) now maintains the load path across the front guard as a heavy vehicle pitches. Beyond 62 mm of residual penetration in a centred guard impact, the solver shares a bounded horizontal position correction by inverse mass. It preserves the combined centre of mass and adds no separating velocity. A pinned pair uses its own squeeze response. The updated matrix peaked at 87.5 mm for the sports car and tug. Its highest separating speed along the road was 5.88 m/s. These are measurements of this scenario. They do not bound every possible impact.

The 63 extreme tests use three closing speeds and update rates per target. At 120 m/s and 30 Hz, 96 substeps allowed 42 mm of travel per sample. The pair solver now allows up to 192, with the count chosen from relative travel and fast corner sweep. Heavy guard alignment uses headings projected onto the road plane. At 120 m/s the Jeep and roller peaked at 57 mm of contact depth, down from 198.5 mm during development. The largest depth over the 63 trials was 70.8 mm. No trial required a reset.

The [sheet](../src/engine/car_sheet.h) adds a grid of 551 points to the standard eight-station body. Eight constraint passes propagate local buckling, with welded boundaries and breakable links. Sampling follows the deformed cage in the mesh worker. The structural solver still integrates 32 outer points and its internal masses. Sheet points have no independent contact impulses. A torn link releases strain and exposes a scar, while the existing detachable pieces provide physical separation. The [mesh test](../tests/test_car_hits.cpp) now applies the same sheet correction. A full export using `HIT_MESH_DIR` on the fleetmesh test checked 21 bodies and five equipment variants against a wall at 100 km/h. The longest stretch ratio among edges at least 5 cm long was 1.85. The [Blender comparison](../tools/dev/crash_gallery.py) renders these bare shells from two angles.

Each [wheel corner](../src/engine/car_corner.h) tracks finite suspension and steering damage, rim distortion, brake loss, tread temperature, wear and relative pressure. Slip work supplies heat. Airflow cools the tread. The parameters are estimates. A rebuild from the saved body shape reconstructs damage and resets tyre history. The [panel sweep](../src/engine/car_panel_motion.h) checks newly detached parts against nearby vehicle boxes for four seconds. It uses a padded centre path. The detached part receives a reaction impulse and the local player can receive the opposite impulse. Traffic receives damage without a second full debris simulation. Soft contacts also feed the crash mixer and particle showers. Engine bay details include hose clamps, battery posts and cables.

## Hinge motion and panel release, 16 December

The [hinge solver](../src/engine/car_flap.h) preserves the sign of a moving panel's displacement. A closing panel stops against its frame. Before this change, taking the absolute value of the angle made the closing half of each oscillation look like another outward swing.

The [vehicle update](../src/engine/vk_engine/car_damage.cpp) includes the change in gravity relative to an upright car, the acceleration of a turning body at the panel and directional airflow at the leading edge of an unlatched bonnet. Bonnet wear depends on the opening angle and forward speed. A closed bonnet, a pure sideways slide and reverse motion produce no aerodynamic wear. Permanent bonnet wear is advanced only for the owning vehicle.

The [release calculation](../src/engine/car_panel_motion.h) retains the previous mounted transform and estimates local velocity and spin from consecutive poses. The loose body starts at the last attached orientation. Any outward clearance already supplied by an open hinge counts toward the initial clearance. Local velocity and spin transferred from the hinge are bounded at 4 m/s and 6 rad/s to guard against a discontinuous change in the surviving mount. Repair clears this history.

Attached parts still use a spring and damper with an estimated opening axis. They do not have individual collision bodies until release. Detached parts retain box collision proxies. The [motion tests](../tests/test_car_hits.cpp) check closing direction, left and right symmetry, wind direction, release from an open hinge, clearance, bounded velocity and a thin-wall impact. They compare bonnet failure time at 30 and 120 Hz under the same forward airflow.

For a bonnet starting at 35 percent strength and 38 m/s forward speed, simulated release took 1.57 seconds at 60 Hz. The 30 and 120 Hz results differed by 0.042 seconds. This measures consistency across time steps. The wear parameters have no real-world calibration.

The [full vehicle run](../build/trshot/fleetComplete/hinges.log) passed 154 cases with 573,794 assertions. In a separate [game run](../build/trshot/hingeRelease.log), scripted blows to the jeep at frame 1500 preceded a 48 m/s frontal launch with 22 cm offset at frame 1668. Both bumpers and all four front wings detached. Peak sampled overlap was 4.84 cm. The [capture](../build/trshot/hingeRelease.png) shows separation. The run did not demonstrate bonnet or door release.

## Extreme frontal impacts, 16 December

The [contact solver](../src/engine/cage_car.cpp) checks how the noses line up on entry. With less than 30 cm lateral displacement, the opposing rails can stay engaged as the sheet folds and the cars start to yaw. While the noses still span most of the narrower vehicle, the solver uses matching rail positions instead of adding a second contact between distant corners of the hull. The crossmember ends have a 75 mm capture margin and tall cab outlines have a 35 mm margin. These are geometric approximations. Narrow offset strikes retain the corner supports. During unloading, a brief loss of normal force used to let a fully folded nose acquire an unrelated corner contact. The solver now retains matched rail geometry while the cars are closely opposed, still overlapping by more than 5 cm along the separating axis and closing at less than 2 m/s or separating. The normal impulse still requires incoming motion.

The [extreme test](../tests/test_car_hits.cpp) drives a jeep against all 21 base chassis. The jeep contributes 60 percent of the closing speed. The oncoming vehicle contributes 40 percent. Each case runs for one simulated second after settling. The three configurations combine speed, alignment and time step, so differences between them cannot be attributed to speed alone.

| Closing speed | Offset | Simulation rate |
| --- | ---: | ---: |
| 252 km/h | 0 cm | 120 Hz |
| 342 km/h | 25 cm | 60 Hz |
| 432 km/h | 0 cm | 30 Hz |

The test checks finite states, emergency resets, contact impulse, relative separation speed, minimum longitudinal distance between centres of mass, sampled penetration and the energy reported by the solver at frame boundaries. The energy diagnostic includes wheel spin, gravity and suspension. It omits beam strain energy. Centre distance is a proxy for pass-through and does not measure passenger survival space.

The [baseline run](../build/trshot/extremeBase.log) had three cases over the 10 cm limit. The [updated run](../build/trshot/fleetComplete/extreme.log) keeps the same limits and measures the maximum sampled penetration before correction. These results cover the simulating vehicles. They do not measure intersections of decorative meshes.

| Scenario | Before | Updated |
| --- | ---: | ---: |
| Tow truck, 342 km/h | 20.44 cm | 5.59 cm |
| Tipper, 342 km/h | 15.99 cm | 5.39 cm |
| Roller, 252 km/h | 13.16 cm | 4.69 cm |
| Extreme set, mean | 6.15 cm | 5.51 cm |
| Extreme set, peak | 20.44 cm | 7.08 cm |

All 152 vehicle tests passed with 573,766 assertions. In the 63 existing head-on cases, peak penetration dropped from 6.3 to 5.7 cm. The roller at 55 m/s improved from 6.3 to 5.0 cm. Offset cases peaked at 5.7 cm, down from 7.0 cm. Crossing and queue peaks held at 6.4 and 5.2 cm respectively.

The [in-game capture](../build/trshot/extremePanels.png) shows the jeep and sports car after a 70 m/s launch with 22 cm offset. The [game log](../build/trshot/extremePanels.log) recorded 5.04 cm peak overlap across 13 contact reports. Both front wings separated from each vehicle, along with the sports car's front bumper. This frame shows the separation phase and cannot verify the flight path of every panel.

### Detaching panels

[Panel motion](../src/engine/car_panel_motion.h) estimates mass from face area and assembly type. It transfers chassis velocity and rotation at the panel centre. The nearest significant dent supplies a lever arm for the release impulse. The linear and rotational parts share a bounded release energy. The collision shape is still a box, with continuous collision detection, independent initial angular velocity and the calculated mass. No independent flexible hinges are modelled after release.

A test launches a door proxy at 90 m/s toward an 8 cm wall and checks that it remains on the incident side. Additional checks cover left and right hits, release while turning, mass and spin limits. The limits are engineering estimates.

## Steering, suspension and crash response, 16 December

The numbered changes below describe behaviour in this build. The tuning values are estimates. Automated checks measure stability and geometry. Steering feel still needs a driver assessment with keyboard and stick.

### Driver response

1. Stick travel starts continuously at the edge of the dead zone.
2. A progressive stick curve gives finer control near centre and retains full lock.
3. Each driver vehicle keeps its own steering hold time.
4. Reversing the steering command resets the long-hold lock allowance.
5. The speed used for steering lock excludes vertical suspension motion.
6. Reverse uses signed slip relative to the direction of travel.
7. Slip compensation fades near rest to prevent parking-speed jitter.
8. Direction changes split the steering frame at centre to avoid overshooting.
9. Steering return assistance changes with speed.
10. Small commands move more slowly at motorway speeds.
11. Countersteering gains rack speed during a developed slide.
12. The rack limits one-frame travel after a rendering stall.
13. The inside front wheel turns more tightly than the outside wheel at low speed.
14. Steering geometry transitions to parallel steer as speed increases.

### Suspension and contact

15. Rebound damping rises as a compressed suspension extends.
16. High-speed compression damping eases over sharp edges.
17. Damaged suspension arms reduce local damping.
18. A folded mount reduces the axle's anti-roll coupling.
19. Anti-roll transfer is bounded by the available load on the unloading tyre.
20. A deflated tyre supports less force in direct wheel-to-wheel contact.
21. A collapsed suspension also limits wheel-to-wheel force.
22. Sliding tyre sidewalls snag less at high relative speeds.
23. Low-speed square bumper impacts have a short elastic response.
24. Heavy side and rear guards return less energy.
25. Deep compression, severe impacts and torn seams suppress the elastic response.
26. Shallow body scrapes slide more easily.
27. Interlocking crushed panels resist tangential sliding more strongly.

### Visible damage

28. Symmetric compression produces a symmetric crown across a lid.
29. Unequal left and right rail shortening angles the crease toward the loaded corner.
30. Stronger shortening sharpens the main ridge.
31. The reverse crease narrows as compression builds.
32. A secondary depression appears between the leading edge and the main fold.
33. Wing flare fades out at the sill.
34. The reverse fold chips paint along its stressed edge.
35. Lighting normals account for the additional folds and lateral wing movement.
36. Missing wheels expose a bent arm, damper and broken joint, with a shaft stub on driven axles only.

The wheel-well parts follow cage deformation. They are modelled remnants and have no independent joints. Panel folds are inferred from rail motion and local impact marks. Actual detached wheels and panels use separate debris bodies.

A stationary jeep struck from behind by the same model reached 1.20 m/s at a 2 m/s approach speed and 18.19 m/s at a 34 m/s approach speed. Peak separating speeds were 0.41 and 2.34 m/s respectively. These are simulation results. No measured vehicle crash data was used for calibration.

The first tuning pass applied depth-dependent friction to end impacts too. The bus-to-truck queue reached 18.9 cm sampled penetration and the pinned sports car reached 15.4 cm at 150 km/h. Keeping longitudinal end contact friction at 0.25 and disabling elastic recovery during wall compression brought these back to 5.2 and 5.6 cm. The pinned saloon remains close to its 10 cm limit at 9.6 cm.

The [vehicle regression log](../build/trshot/fleetComplete/ride.log) records 149 passing cases and 564,480 assertions. The [previous run](../build/trshot/fleetComplete/drive.log) used the same fleet comparisons. Penetration below is sampled before correction, in centimetres.

| Scenario | Runs | Previous mean | New mean | Previous peak | New peak |
| --- | ---: | ---: | ---: | ---: | ---: |
| Head-on | 63 | 4.38 | 4.22 | 5.70 | 6.30 |
| Rear | 42 | 3.15 | 2.91 | 3.87 | 3.87 |
| Crossing | 63 | 4.63 | 4.55 | 6.30 | 6.40 |
| Queue | 5 | 3.94 | 4.22 | 4.00 | 5.20 |
| Offset | 37 | 5.02 | 4.97 | 7.10 | 7.00 |

The roller at 55 m/s, a refueller crossing at 90 degrees and the bus-to-truck queue set the higher peaks. Lower mean frontal overlap and lower mean frontal correction do not guarantee improvement in each individual crash.

## Driveline damage, 16 December

The player and vehicles in active soft-body collisions use the same axle damage inputs. The gearbox progressively loses drive when the engine support moves 16 to 34 cm toward the next inboard support. On a front-engine car, transverse tunnel deflection of 17 to 43 cm reduces rear drive. The gearbox and prop shaft retain the worst damage until repair. These thresholds are estimates.

The [wheel solver](../src/engine/cage_car.cpp) treats severe suspension shear (arm damage of 0.94) or a missing wheel as an open shaft. An open or torque-biasing differential then loses drive on that axle. A locked differential keeps the surviving wheel's original share. The other axle keeps its configured share. This conservative model omits preload and torque redistribution after breakage.

With no drive path left, the crank spins independently under engine torque and drag. The audio system receives the updated rpm, clutch state and transmitted load. Attached wheels still roll and brake. Shaft failure is inferred from damage geometry. Individual joints and broken shafts have no independent meshes or rigid bodies.

The [drivebreak tests](../tests/test_car_hits.cpp) inject gearbox failure and repair across the fleet. Focused jeep cases cover a folded suspension, a broken prop shaft, missing wheels, locked and unlocked differentials, flywheel inertia, coasting and braking. The fleet check injects the failure at the transmission input and does not measure real crash thresholds.

## Wheel and impact follow-up, 16 December

The front contact solver now derives the central overlap band from both nose widths. It keeps the cross members loaded through moderate lateral drift. Glancing impacts outside that band can still engage corner supports. The roller case at 55 m/s closing speed fell from 9.4 cm to 5.4 cm. The [side-camera replay](../build/trshot/wheelSlam.png) used a stationary sports car and a jeep launched at 34 m/s with a 22 cm offset. The measured peak overlap was 5.79 cm. The capture shows separation after the first impact. A single frame cannot verify the entire compression phase.

A lower support displaced inward by more than 52 percent of the tyre radius or pushed toward the cabin by more than 64 percent can now pinch the tyre. These thresholds are engineering estimates. Vertical movement alone does not trigger a puncture. At still higher shear the existing hub failure takes priority. The chassis checks also apply against the environment when no other vehicle is active.

The effective radius drops to 72 percent over about 175 ms. Suspension, wheel speed, road contact, slip, tyre drag and wheel-to-wheel contacts use this radius. Both vehicles receive the wheel damage state. The visible hub drops with the suspension. Smoke, skid marks and rim sparks on the driven vehicle follow the contact height. These are effective-radius and axle-alignment approximations. The tread, rim and individual suspension links do not yet have separate deformable meshes.

Tests cover inward, outward, vertical and longitudinal movement at 84 wheel positions across the 21 base chassis. The two-car test checks deflation, contact height, open and locked differential behaviour and reinflation. The replay is a general impact check. Its screenshot alone does not establish a puncture.

The [shared-build vehicle suite](../build/trshot/fleetComplete/wheels.log) passed 140 cases and 561,955 assertions. Peak sampled depth across 63 head-on tests fell to 5.7 cm. Peaks in rear impacts (3.87 cm), crossings (6.3 cm), offset hits (7.1 cm) and four-car queues (4.0 cm) were unchanged.

## Fleet verification, 16 December

The next pass added [vehicle structure profiles](../src/engine/car_structure.h) to all 21 body types. The five equipment variants use their pickup or van profile, with their own equipment geometry, payload, balance and damage identity. The structure is still based on eight cross sections. The additional links resist compression between existing points. They do not add chassis mass or carry tension. End sections may fold. Crushed non-neighbouring rails on the same side can bear against one another at one fifth of the original section depth. These dimensions and thresholds are estimates.

The first run with the new stops produced 14.2 cm of sampled penetration in the bus-led four-car queue. With the flattened rail thickness it returned to 3.7 cm. Projecting extreme beam lengths before reconstructing velocities also fixed a 39.6 kJ one-step energy spike in the previously damaged corner test. The 99 selected cases passed with 541,553 assertions. The subsequent shared build retained the equipment balance after applying handling presets. The wider selection passed all 138 cases with 560,730 assertions, including handling, steering, roll, drivetrain, entry, wheel hub, landing and collision tests. The 21 roof drops, 21 narrow post hits and 42 subsequent impacts use the test world's contact points. They do not validate every tree or roadside prop in the game.

| Scenario | Peak sampled overlap |
| --- | ---: |
| 63 head-on runs | 9.4 cm |
| 42 rear impacts | 3.87 cm |
| 63 crossing runs | 6.3 cm |
| 37 offset records | 7.1 cm |
| Five four-car queues | 4.0 cm |

The rear rose 17.2 cm and 18.9 cm in the pinned saloon and sports car cases at 100 km/h, and 72.2 cm and 89.7 cm at 150 km/h. At 30 and 60 km/h the rear stayed down. In this earlier run the highest frontal overlap was the roller at 55 m/s closing speed. The worst pinned run reached 9.4 cm. Sampled overlap does not bound visible clipping.

### Body geometry review

The [mesh test](../tests/test_car_hits.cpp) drives each model into a fixed wall at 27.78 m/s. After 80 steps at 120 Hz it restores the bent shell and maps the original vertices through the damage code. Triangle edges under 5 cm are excluded from the stretch ratio. Edges shared by two triangles are counted per triangle. The export contained 2,797,455 vertex records including repeated vertices. All 1,145,338 qualifying edge measurements on the 26 complete meshes stayed below twice their original length. Maximum stretch on the pickup fell from 9.53 to 1.74 and on the sports car from 9.38 to 1.73. This guards against spikes and gross stretching. It does not check every possible fold or contact.

To reproduce the two views from the repository root in PowerShell, use a build with the test executable and Blender 5.3 installed.

```powershell
$env:HIT_MESH_DIR = (New-Item -ItemType Directory -Force build/trshot/fleetComplete).FullName
& build/tests/vibe_tests.exe '[fleetmesh]' -r compact
& 'C:/Program Files/Blender Foundation/Blender 5.3/blender.exe' -b -t 4 --python-exit-code 1 --python tools/dev/crash_gallery.py -- $env:HIT_MESH_DIR
Remove-Item Env:HIT_MESH_DIR
```

Open the generated [gallery](../build/trshot/fleetComplete/index.html) locally. The [Blender tool](../tools/dev/crash_gallery.py) renders the original and deformed body surfaces at matching scale with diagnostic materials. Wheels, separately drawn accessories, window shards, loose parts, damage decals, refined panel seams and in-game lighting need separate Vulkan captures. The truck and utility cabs still have broad smooth surfaces. The side views show how much of the jeep and truck nose can collapse. Compare that intrusion and engine position with real measurements before using these as physical references.

## Structural and component pass, 16 December

The private build adds progressive member yield, damage at suspension and powertrain mounts, exposed tyre contact, limited resistance at torn contact patches, split panel edges, damaged lamps, fluid patches and roadside deformation. The renderer still needs a frame-by-frame review for each vehicle. An automatic skin test measures vertex positions. It cannot certify the appearance of an exposed engine bay or a torn door.

A solo jeep approaching the guardrail at 90 km/h and 25 degrees triggered two deformation updates. Its speed after 0.6 s was 72.7 km/h, compared with 74.6 km/h on the same approach before correcting the barrier normal. These are replay observations. The barrier still uses displaced posts with updated collision shapes rather than a flexible beam solver.

All 74 selected cases passed in the private build (494,413 assertions across softpair, softfleet, car_hits, car_damage and crash). The maximum sampled overlap was 9.4 cm in 63 frontal runs, 3.87 cm in 42 rear runs, 6.3 cm in 63 crossing runs, 7.1 cm in 37 offset records and 4.0 cm in five four-car queues. The frontal maximum increased from 5.7 cm in the earlier pass. The roller at 55 m/s closing speed needs further work. The bus at that speed reached 4.3 cm. These figures measure solver samples and do not bound visual mesh clipping.

With the target pinned, saloon and sports car rear lift was zero at 30 and 60 km/h, 17.2 and 18.9 cm at 100 km/h and 72.1 and 90.2 cm at 150 km/h. The pinned saloon still reached 9.8 cm overlap at 150 km/h. A separate four-vehicle replay on grass measured 3.55 cm peak overlap. Both graphical replays preceded the final change to centred head-on patch retention.

## Current solo collision path

An approaching impact at any angle can activate up to seven additional chassis with their own tyres, suspension and deformable structures. The game checks swept car outlines two frames ahead and gives the earliest eligible hit priority. Closing speed and car ID break ties. The partner must be eligible parked or traffic stock with a usable cage. Other traffic stays lightweight. Vehicles beyond the current admission limit use the lighter collision path. In multiplayer the host can also activate its own traffic and unoccupied local cars near the host driver. A connecting machine or a client uses the lighter response. When another driver takes control, the host releases the local collision partner and keeps the ordinary collision proxy. Set `VIBE_SOFT_PAIR=0` for comparison.

The solver samples the lower cross member and, for opposing noses, the upper rail. It follows the next cross member when a folding bumper exposes it. Without that check the off-roader could penetrate the truck floor by 21 cm. Contact corrections move the loaded nodes and their tied mass together. Returning to the original traffic proxy requires the original envelopes to separate with 12 cm clearance for 0.65 s and low vertical and angular speed. An overlapping group can stay active while the player is nearby. A stopped car more than 20 m from the driver can return to traffic after the same settling interval if it clears the player's envelope.

Binding begins at activation. The renderer subdivides large panel triangles near the ends, uses measured beam shortening to form folds, and requests the full yielded shape on each write. A temporary longitudinal fit moves the attached skin toward the new end positions until the worker and GPU finish. This can briefly shorten the cabin too. Wheel poses and loose debris remain independent.

## Changes on 16 December

The first four cars in a connected group have reserved slots. Above that the world admits one more per tick up to eight when the projected cost stays under 25% of the tick. The projection scales the last measured solver time by the change in car count and lets peak measurements decay by 10% per tick. The estimate can miss a spike when several vehicles hit at once. Cars stay active through an impact even when the estimate is high.

The group takes shorter shared steps at high closing speed. When the sampled shells miss each other, the solver checks moving edges for a crossing during the step. It bisects sign changes in coplanarity and tests both segment parameters. Parallel, coplanar and multiple crossings within one step can still escape this test. The next tick can reuse a contact location when both estimated endpoints are within 8 cm and the normal still agrees. It recomputes forces from current velocities.

End diagonals can tear at 31% elongation. The saved length for a failed tie is 132% of its original length. On traffic reactivation the solver uses that value to identify failed ties and fits the remaining springs to the saved shape. The outer rails stay connected. A secondary crease forms in deeply crushed upper panels. Mount separation can open a latch, tear a panel or crack a window on vehicles with the corresponding mesh assignments. Suspension damage affects wheel tilt and tyre grip.

The engine model estimates damage from movement of the lower crossmembers, with rear mounts for the sports car and bus. Radiator damage drains coolant and can lead to steam, overheating and permanent power loss. A bent centre tunnel reduces drive to the rear axle on front-engine vehicles. These are local damage estimates. Engine blocks, drivetrain parts and individual hinges still lack independently simulated masses. The coolant and temperature model is local to the game session.

### Verification on 16 December

The regular build passed 70 cases with 494,359 assertions in the softpair, softfleet, car_hits, car_damage and crash categories. The fleet fixtures cover 21 tuned body types. The table compares maximum sampled overlap before correction for identical fixtures at the start and end of this pass.

| Test | Runs | Before | After |
| --- | ---: | ---: | ---: |
| Head-on | 63 | 9.7 cm | 5.7 cm |
| Rear | 42 | 4.76 cm | 3.85 cm |
| Crossing | 63 | 6.5 cm | 6.1 cm |
| Four-car queue | 5 | 5.8 cm | 4.0 cm |

Mean cumulative correction fell from 11.16 to 9.03 cm head-on and from 10.85 to 8.58 cm crossing. In the 90-degree refueller test, the earlier support calculation could select points 6.3 m apart along the vehicle. For vehicles of 10 tonnes or more, the contact now interpolates between exposed pillars within 45 mm of the support plane when the offset exceeds 35 cm. This reduced the peak from 6.9 to 6.1 cm.

In a heavy rear impact the solver checks the upper nose against the lower crossmember as well as matching rows. The model approximates the depth of a guard using a vertical reach of 85 cm between opposing rows. It takes up residual drift above 12 mm and limits that correction to 3.5 m/s. The four-car SUV to truck case fell from 7.4 to 4.0 cm. The regression limits are now 6 cm for the four-car queues and 6.5 cm for the crossing tests.

### Wall squeeze

The `[squeeze]` fixture sends the off-roader into a stationary saloon or sports car with 35 mm of clearance to a solid wall. Controls repeat each run with the wall removed. The two bodies use the same deformable solver as other solo car contacts.

A forward collision with a vehicle bearing against an opposing static face can load the lower structure as the ends crush. From 8 to 36 cm of combined compression the model gradually shifts up to 85% of the normal impulse toward a line 26 cm above the higher vehicle base. The maximum lever adjustment is 85 cm. Both chassis receive opposing changes in angular momentum. The solver limits the extra rotational work to 65% of the energy removed by normal contact. The remaining tyre load and suspension travel determine when the rear tyres leave the ground. These are tuning values for the game.

| Speed | Rear lift against saloon | Rear lift against sports car |
| --- | ---: | ---: |
| 30 km/h | 0 cm | 0 cm |
| 60 km/h | 0 cm | 0 cm |
| 100 km/h | 16 cm | 18 cm |
| 150 km/h | 92 cm | 93 cm |

Lift measures the smaller rear hub height above its settled value while both tyres are out of contact. The free-target controls showed no simultaneous rear lift. The tests check peak energy including node motion, gravity, wheel spin and suspension springs. They exclude beam storage. Results apply to these vehicle pairings on a flat test surface.

### Uneven-ground replay

A 30 m/s off-roader struck a sports car, saloon and truck on the grass near the houses. The first pair approached with 32 cm of vertical offset. The lower rails missed and the shell penetrated by 55.91 cm before the solver caught it. When two upright cars facing the same direction differ in base height by more than 10 cm at initial contact, the solver now checks both rows and their cross-height contacts within an 85 cm reach. This is a geometric approximation limited to vehicles whose shells overlap vertically. The same replay reached 5.26 cm after the first change and 3.59 cm after the wall squeeze pass. Two isolated rear-impact tests place the sports car 32 cm higher and lower than the off-roader. They reached 3.71 and 4.08 cm respectively.

Reproduce with `VIBE_TEST_JEEP=0,0`, `VIBE_TEST_CAR_SLAM=1668,30,2,0`, `VIBE_TEST_PILEUP=truck`, `VIBE_NO_NPC=1` and `VIBE_LOG_CRASH4=1` over 1,805 frames. The reported distances measure sampled contact before solver correction. They do not measure triangle intersections in the rendered image.

### Eight-car queue

In the new eight-saloon test the first car starts at 24 m/s with 10 cm gaps. All seven contacts transmitted force, peak overlap was 3.65 cm and peak translational kinetic energy was 99.14% of the starting value. This test directly supplies eight participants to the solver. It bypasses the live traffic admission budget.

The offset mesh export showed an upward fold at the grille and rear deck. The peak acceleration in that fixture rose from 21.20 to 21.77 g. The export excludes frame latency, streamed geometry updates and debris. The regular game was rebuilt after the active play session ended.

## Four-car pileups (15 December)

Direct approaches use the existing time-of-impact check. The game also checks each live vehicle's solved position and velocity against nearby candidates. A moving car can promote the next one in a queue. Cars already touching can join before a shove reaches them. During an imminent impact above 8 m/s, aligned vehicles in the path can also join within the incoming two-frame sweep plus 15 cm, capped at a 50 cm gap. The cap is four chassis including the driver, giving at most six contact pairs per substep.

All members share the shortest timestep. The solver advances suspension and beams once per chassis, then exchanges impulses on every contacting pair before advancing again. The world excludes all live proxies. Traffic-to-traffic contacts place material marks on the two vehicles involved. The previous plate impulse is skipped between live members.

The `[pileup]` fixture sends an SUV at 28 m/s into a saloon, a sports car and a final stationary vehicle. Bumper gaps are 35 cm. A separate control compares a passing vehicle with one advanced alone. Tests cover ordering, velocity, translational energy, orientation, resets and contact between nonadjacent cars. Energy here excludes rotation, elastic storage and vertical potential.

| Striker | Final vehicle | Impulse at last contact pair (kN·s) | Peak contact depth (mm) | Peak forward speed of final vehicle over 2 s (m/s) |
| --- | --- | ---: | ---: | ---: |
| SUV at 28 m/s | Saloon | 18.42 | 40 | 9.49 |
| SUV at 28 m/s | Truck | 35.35 | 58 | 6.23 |
| SUV at 28 m/s | Bus | 48.16 | 43 | 3.70 |
| Truck at 22 m/s | Bus | 72.39 | 52 | 5.50 |
| Bus at 18 m/s | Truck | 63.24 | 43 | 11.46 |

The truck-led queue previously reached 421 mm of sampled penetration. Aligned rear impacts involving a vehicle heavier than 4 tonnes now track both rows of the end frame and follow the adjacent cross member when it becomes exposed. The peak ratio of translational energy to initial energy was at most 0.9993 across these five runs. All vehicles stayed upright. The solver skips the group once all members meet the existing rest criteria for 1.5 seconds together. Driver input, an impulse or a newly activated car wakes the group.

Use `VIBE_TEST_CAR_SLAM=1668,30,2,0`, `VIBE_TEST_PILEUP=1`, `VIBE_NO_NPC=1` and `VIBE_LOG_CRASH4=1` for the staged queue. Replace `1` with `truck` or `tipper` to request an available parked model. The bus template is outside the normal parked roster. Use the physics fixture for the bus. Confirm both staged vehicles in the log. The original rendered queue used a smoke exclusion box based on wheel positions. With a truck that produced 191 mm of initial overlap at activation, before the driver made contact. The test now uses the rest cage ends for spacing and the solo approach sweep uses the same longitudinal bounds. A repeat with the truck, saloon, sports car and off-roader at 30 m/s on road 500 activated all four together. Peak sampled depth fell to 38.6 mm. Across 78 contact ticks with four chassis, the physics step averaged 0.64 ms on this machine. Each group record sums the impulses over unique pairs. The time covers the physics tick and excludes the mesh work and rendering.

## Head-on verification

- On the test road at position 500, use `VIBE_TEST_CAR_SLAM=1668,40,4,0` and `VIBE_NO_NPC=1`. The off-roader reached the parked sports car at 38.1 m/s. Switching only the collision mode changed minimum distance between body origins from 1.67 to 3.08 m and peak frame deceleration from 91.1 to 40.4 g. The previous path sent the other car over 87 m away within 1.5 s. The two-chassis run reached 4.66 m separation at 1.5 s. Peak sampled contact depth was 45 mm and accumulated position correction was 77 mm. Frame peaks depend on timing.
- With traffic and `VIBE_TEST_CRASH=1668,7,90`, two off-roaders met at 34.6 m/s. Peak sampled depth was 39 mm. The second chassis activated and released. The pair step averaged 0.39 ms over 14 contact ticks on this machine, excluding rendering and activation.
- The flat-road fixture runs an off-roader against each of 21 tuned bodies at 25, 40 and 55 m/s closing speed. The first target stands still and the other two approach. All 63 runs stayed upright without resets. Maximum sampled depth was 97 mm against the roller at 55 m/s. The additional front outline samples reduced peak penetration on the refueller from 638 to 73 mm and on the crash tender from 620 to 73 mm. Total correction reached 187 mm in one run. These are simplified vehicle parameters and sampled contacts. Visible overlap, integrated drift and contact depth are separate measurements.
- The first shared build test run passed 96 cases. The further offset pass below was verified in the softbody build.

## Offset and repeat impacts

The off-roader approaches at 24 m/s and the other car approaches at 12 m/s. Each target starts 0.65 m to the right, 1.10 m to the left or 1.10 m to the right. A fresh striker then hits the same target after its saved deformation has been restored and the suspension has settled. This fixture isolates structural damage. It does not simulate traffic AI, a missing wheel or a continuous pile-up.

Maximum sampled penetration in cm across the six runs per target is shown below. This includes the contact depth before positional correction. A sudden change of projection can produce a large reading even when the cars have not moved by that distance in a single step.

| Target | Previous | Updated |
|---|---:|---:|
| Off-roader | 60.8 | 7.6 |
| Sports car | 68.4 | 5.8 |
| Saloon | 61.1 | 5.1 |
| Van | 74.7 | 5.3 |
| Truck | 63.4 | 5.9 |
| Bus | 13.8 | 8.4 |

Previously 26 of 36 runs exceeded 10 cm. All 36 now pass. The solver checks intermediate road-plane directions in ten-degree increments as opposing noses fold. Two support samples on the lower and upper frame catch corners between the triangle samples. This approximates a continuous upright frame and can transfer load between points at different heights. Check load location and angular response in rendered oblique crashes before extending this approximation to other orientations.

The selected regression suite passed 97 cases. The earlier observations below describe intermediate revisions.

In `vk_engine/jeep.cpp`, the approach check nominates a car. In `physics_world.cpp`, the world excludes its proxy from the pair's queries. In `cage_car.cpp`, both structures solve suspension, tyres and beams, then exchange impulses through triangles of their deformed shells. The contact weights distribute the force to both sets of nodes. Mass-weighted position correction handles drift separately. The renderer receives the second vehicle's chassis, wheel poses and yielded shape. Both cars use beam overload to damage nearby parts.

## Crossing traffic

The off-roader approaches at 22 m/s. A stationary vehicle stands across the road at 90 degrees. In two further runs it moves at 9 m/s at 60 and 120 degrees. The 21 tuned models give 63 cases. Maximum sampled penetration reached 6.5 cm. Accumulated position correction still reached 21.3 cm. These are flat-road fixture results.

The new side contacts sample seven transverse locations along each of the sill and waist rails. Each sample uses the same transverse coordinate on both vehicles. At a flat supporting edge, adjacent exposed points share the load to reduce alternating torque. The solver refines the separation direction near the flank. The supporting points remain a simplified representation of a real door and pillar assembly.

For a side load, beams between the axles that reach the struck side yield more readily within 1.35 m of the contact. At the center of the strike the yield threshold is 12% of the usual value, with the contribution from payload capped at 3 tonnes. Wider pillar spacing allows an additional local fold in the side skin. Normal thresholds return after the step. In the 90-degree test the largest inward displacement of a struck-side node rose from 2.6 cm to 6.1 cm for the sports car and from 0.6 cm to 5.4 cm for the saloon. The truck reached 36.8 mm, the tipper 40.3 mm and the bus 2.2 mm. The bus structure remains very stiff. The renderer also subdivides lower side panels on long bodies to let the skin fold between pillars. These values reflect model tuning, with no calibration against physical crash data.

A second check uses a 22 m/s perpendicular strike and deforms the subdivided body mesh using the contact marks and final cage. Within 2 m of the center, the largest inward movements were 42 mm on the truck, 61 mm on the bus and 54 mm on the tipper. The corresponding peak absolute movements across the vehicle were 22, 2 and 31 mm. These include the cosmetic skin fold, so they do not measure structural intrusion.

## Earlier contact pass

The solver follows up to eight projecting corners per car in addition to the 15 interior rays. Contact damping rises with compression until the shell reaches a hard stop at 23 mm. The separation correction allows 8 mm of drift and limits the rate using the approach speed. It shifts both bodies without changing their velocities. This can move the bodies farther than integrating velocity predicts. Record accumulated correction before using this solver for general driving.

The outer end beams scale their yield using at most 3,000 kg of vehicle mass so that payload does not reinforce the bumper indefinitely. This is a tuning choice. The actual mass still determines inertia. In the offset bus test, maximum sampled skin movement increased from 5 to 65 mm. The centered bus test still produced only 4 mm of maximum node movement.

The strongest contact carries coordinates on both original triangles. Material marks add a local fold up to 28 mm and a scratch based on impulse and slip. Holding a contact at the same strength does not deepen the fold. The renderer can request a new mesh every 40 ms during a nearby strike, subject to pending work and GPU synchronization. This faster upload path still needs an in-game timing check.

The flat-road off-roader into sports car test starts at 22.5 m/s with a 65 cm offset. It measured 14.73 g over a 1/60 s interval, 16.8 mm peak sampled overlap and final speeds of 10.20 and 10.35 m/s at 600 ms. Both meshes showed abrasion. Set `HIT_PAIR_OUTPUT` to a file path and run the test named `Offset rear hit*` to export 36 samples with frame, vehicle, XYZ relative to the off-roader, local displacement and scratch strength. This fixture uses simplified driving parameters and live node positions. It does not measure rendered frame lag or reproduce the slope of the earlier replay.

## Initial replay and regression checks

- The no-impact road run at road position 500 logged 22 samples at 120-tick intervals. There were three to six nearby vehicle proxies in 21 samples and none at startup. All 22 samples recorded zero extra active chassis. This checks activation on that route. It does not measure overhead in a traffic jam.

- `[softpair]` reverses solver roles, checks centered and offset impacts and runs a near miss. With the cars falling together, horizontal momentum error was about 0.01%. The recorded energy fell from 219 to 120 kJ without exceeding its initial reading. This diagnostic omits stored beam energy and does not close the full energy budget.
- `[softfleet]` uses the real body meshes and wheel dimensions with a simplified driving fixture. A saloon starts at 16.7 m/s against each stationary target, centered and 0.65 m off center. All 32 one-second runs stayed upright without resets. The offset ambulance case originally tipped about 68°. Restricting the escape direction to the road plane for upright cars on the same level and sampling the sill and top edge reduced it to under 3°.
- A rendered off-roader into a sports car at 22.5 m/s closing speed recorded 8.4 mm maximum sampled depth. The pair step averaged 0.34 ms over 34 logged contact ticks on this machine. This excludes activation, rendering and traffic management. Peak frame deceleration was 26.5 g versus 13.5 g in the previous replay. The sharp initial hit needs work. Compare fixed-time force traces before tuning since frame sampling affects peak g.
- The replay exposed a rendering bug. Distance checks used the on-foot player 2.8 km away. The sports car accumulated 24 changes with none drawn. Using the driving camera brought the car into range. In the final capture the renderer had applied 31 of 32 updates to the sports car and 22 of 23 to the off-roader. The sports car mesh moved up to 32 cm but logged no scratches. The quarter-second mesh update interval can also leave the visible crush behind the physics.

## Current rear impact fleet results

The first two columns of measurements give the deepest sampled shell overlap **before correction** in cm. A large value can indicate late contact or a change in which face the sample hits. It does not measure final rendered intersection. The last column gives the largest sampled displacement of a body vertex in local space after the offset hit, including whole-body bending. It does not measure bumper crush alone.

| Target | Centered cm | Offset cm | Mesh shift cm |
|---|---:|---:|---:|
| sportscar | 2.33 | 2.97 | 35.5 |
| saloon | 3.37 | 3.45 | 37.8 |
| muscle | 3.53 | 3.29 | 60.6 |
| hatchback | 3.61 | 3.61 | 45 |
| roadster | 3.83 | 3.9 | 36.3 |
| jeep | 3.39 | 3.34 | 42.4 |
| pickup | 3.42 | 4.76 | 65.9 |
| suv | 3.36 | 3.55 | 38.6 |
| van | 2.85 | 3.41 | 38.5 |
| truck | 2.63 | 3.76 | 60 |
| bus | 2.78 | 3.89 | 20.2 |
| banger | 3.37 | 3.46 | 60.5 |
| police | 3.37 | 3.45 | 37.7 |
| estate | 3.65 | 3.57 | 40.7 |
| ambulance | 2.79 | 2.9 | 37.5 |
| tipper | 2.84 | 3.59 | 47.5 |
| towtruck | 2.90 | 3.61 | 41.3 |
| roller | 4.09 | 4.18 | 39.5 |
| tug | 2.21 | 3.20 | 6.4 |
| refueller | 2.89 | 3.96 | 28.8 |
| crashtender | 3.79 | 4.10 | 19.4 |

All 21 body folders have enabled handling profiles. The tow truck, roller, tug, refueller and crash tender now participate in both structural and skin tests. Damage marks sample the nearest point along each compressed beam, so a fold between pillars still receives the measured shortening. The banger paint variants share the body geometry. Set `HIT_FLEET_OUTPUT` to an output path to export the sampled body projections during the test. They exclude wheels, glass effects, detached pieces and the full render pipeline. Rendered runs covered the off-roader against a sports car and another off-roader.

## Part assignments in the game

The loader reported the following assignments across all 21 bodies. A missing group can be intentional for a particular body style. Confirm the geometry and attachment points before adding breakable pieces.

- The bus, roller, tug, refueller and crash tender reported zero assignments for all listed detachable exterior groups. The bus can show a local dent but lacks independent detachable panel responses.
- The van, SUV, ambulance, truck, tipper and tow truck have bumper and door groups but no separate bonnet group. The open jeep lacks door, mirror and boot groups. The banger and roadster lack mirror groups.
- The sports car, saloon, muscle car, hatchback, pickup, police car and estate have assignments in every logged exterior category. Counts alone cannot verify hinge placement or break thresholds.

## Remaining work

1. **Missed edges and abrupt initial loads.** Discrete samples can miss a thin corner. Track persistent contacts across substeps and test swept edges against moving triangles. Record residual overlap and visible separation independently. Repeat the ambulance, saloon, police and bus cases first.
2. **Structural detail.** Give the bumper, rails, mounts and rear panels their own mass and yield data. Check the centered bus impact, the increased tipper deformation and remote bending at the opposite end of the sports car and banger. Validate against measured force, crush and rebound data before claiming physical fidelity.
3. **Visible failure.** The coarse shell can warp large painted surfaces together. Review folding along panel seams, hinge and latch failure, glass, paint transfer, wheel intrusion and broken suspension in close-up. Beam overload alone cannot reproduce those effects. All 21 body folders now participate in the automated tests. Check the five utility bodies in rendered replays as well.
4. **Traffic handover and coverage.** Test a second impact with pre-existing damage, wheel loss, oblique side and offset head-on collisions, a kerb, roof landing and chain reactions. Preserve damaged running gear during reactivation. Measure frame times for the current connected groups before expanding the eight-car limit or enabling network play.

For repeatable captures use `VIBE_LOG_CRASH4=1` for contact records and `VIBE_LOG_CAGE=1` for proxy and active partner counts. The contact trace reports summed normal impulse divided by tick duration as mean normal load. It includes only ticks with contact. Wall-clock log times can repeat for multiple physics ticks per frame.
