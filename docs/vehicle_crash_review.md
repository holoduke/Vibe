# Two-car crash review · 15 December 2026

## Current solo collision path

An approaching impact at any angle can activate one additional chassis with its own tyres, suspension and deformable structure. The game checks swept car outlines two frames ahead and gives the earliest eligible hit priority. Closing speed and car ID break ties. The partner must be eligible parked or traffic stock with a usable cage. Other traffic stays lightweight. Additional partners and multiplayer retain the previous collision path. Set `VIBE_SOFT_PAIR=0` for comparison.

The solver samples the lower cross member and, for opposing noses, the upper rail. It follows the next cross member when a folding bumper exposes it. Without that check the off-roader could penetrate the truck floor by 21 cm. Contact corrections move the loaded nodes and their tied mass together. Returning to the original traffic proxy requires the original envelopes to separate with 12 cm clearance for 0.65 s and low vertical and angular speed. A stationary pair pressed together can keep the extra chassis active.

Binding begins at activation. The renderer subdivides large panel triangles near the ends, uses measured beam shortening to form folds, and requests the full yielded shape on each write. A temporary longitudinal fit moves the attached skin toward the new end positions until the worker and GPU finish. This can briefly shorten the cabin too. Wheel poses and loose debris remain independent.

## Head-on verification

- On the test road at position 500, use `VIBE_TEST_CAR_SLAM=1668,40,4,0` and `VIBE_NO_NPC=1`. The off-roader reached the parked sports car at 38.1 m/s. Switching only the collision mode changed minimum distance between body origins from 1.67 to 3.08 m and peak frame deceleration from 91.1 to 40.4 g. The previous path sent the other car over 87 m away within 1.5 s. The two-chassis run reached 4.66 m separation at 1.5 s. Peak sampled contact depth was 45 mm and accumulated position correction was 77 mm. Frame peaks depend on timing.
- With traffic and `VIBE_TEST_CRASH=1668,7,90`, two off-roaders met at 34.6 m/s. Peak sampled depth was 39 mm. The second chassis activated and released. The pair step averaged 0.39 ms over 14 contact ticks on this machine, excluding rendering and activation.
- The flat-road fixture runs an off-roader against each of 16 tuned bodies at 25, 40 and 55 m/s closing speed. The first target stands still and the other two approach. All 48 runs stayed upright without resets. Maximum sampled depth was 62 mm against the van. Peak separating speed along the road was 3.0 m/s across the set. Total correction reached 187 mm in one run. These are simplified vehicle parameters and sampled contacts. Visible overlap, integrated drift and contact depth are separate measurements.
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

The off-roader approaches at 22 m/s. A stationary vehicle stands across the road at 90 degrees. In two further runs it moves at 9 m/s at 60 and 120 degrees. The 16 tuned models give 48 cases. Before this pass the experimental solver exceeded 10 cm of sampled penetration in 34 runs, reaching 62.9 cm. The updated solver stayed within 5.8 cm in all 48. Accumulated position correction still reached 21.3 cm. These are flat-road fixture results.

The new side contacts sample seven transverse locations along each of the sill and waist rails. Each sample uses the same transverse coordinate on both vehicles. At a flat supporting edge, adjacent exposed points share the load to reduce alternating torque. The solver refines the separation direction near the flank. The supporting points remain a simplified representation of a real door and pillar assembly.

For a side load, beams between the axles that reach the struck side yield more readily within 1.35 m of the contact. At the center of the strike the yield threshold is 12% of the usual value. Normal thresholds return after the step. In the 90-degree test the largest inward displacement of a struck-side node rose from 2.6 cm to 6.1 cm for the sports car and from 0.6 cm to 5.4 cm for the saloon. The bus still showed under 1 mm. These values reflect model tuning, with no calibration against physical crash data.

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
| tipper | 4.75 | 5.58 | 60.3 |

Tow truck, roller, tug, refueller and crash tender passed geometry checks only. They lack enabled handling profiles. The banger paint variants share the body geometry. Set `HIT_FLEET_OUTPUT` to an output path to export the sampled body projections during the test. They exclude wheels, glass effects, detached pieces and the full render pipeline. Rendered runs covered the off-roader against a sports car and another off-roader.

## Part assignments in the game

The loader reported the following assignments across all 21 bodies. A missing group can be intentional for a particular body style. Confirm the geometry and attachment points before adding breakable pieces.

- The bus, roller, tug, refueller and crash tender reported zero assignments for all listed detachable exterior groups. A bus impact therefore has very little local visual response even when the structure takes a load.
- The van, SUV, ambulance, truck, tipper and tow truck have bumper and door groups but no separate bonnet group. The open jeep lacks door, mirror and boot groups. The banger and roadster lack mirror groups.
- The sports car, saloon, muscle car, hatchback, pickup, police car and estate have assignments in every logged exterior category. Counts alone cannot verify hinge placement or break thresholds.

## Remaining work

1. **Missed edges and abrupt initial loads.** Discrete samples can miss a thin corner. Track persistent contacts across substeps and test swept edges against moving triangles. Record residual overlap and visible separation independently. Repeat the ambulance, saloon, police and bus cases first.
2. **Structural detail.** Give the bumper, rails, mounts and rear panels their own mass and yield data. Check the centered bus impact, the increased tipper deformation and remote bending at the opposite end of the sports car and banger. Validate against measured force, crush and rebound data before claiming physical fidelity.
3. **Visible failure.** The coarse shell can warp large painted surfaces together. Review folding along panel seams, hinge and latch failure, glass, paint transfer, wheel intrusion and broken suspension in close-up. Beam overload alone cannot reproduce those effects. Check the five remaining models after authoring their running gear and structures.
4. **Traffic handover and coverage.** Test a second impact with pre-existing damage, wheel loss, oblique side and offset head-on collisions, a kerb, roof landing and chain reactions. Preserve damaged running gear during reactivation. Expand to connected groups with a measured CPU budget before enabling pile-ups or network play.

For repeatable captures use `VIBE_LOG_CRASH4=1` for contact records and `VIBE_LOG_CAGE=1` for proxy and active partner counts. The contact trace reports summed normal impulse divided by tick duration as mean normal load. It includes only ticks with contact. Wall-clock log times can repeat for multiple physics ticks per frame.
