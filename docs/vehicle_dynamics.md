# Vehicle dynamics and crash checks

Updated 2026-12-19. This covers the cage solver used for the driven car, race opponents and active crash partners. Traffic outside that group keeps its cheaper motion model.

## From the road to the chassis

Each [upright](../src/engine/car_suspension.h) follows two unequal control arms and a steering link. Vertical travel sets the arm arcs. The lateral tyre load and its moment at the upright deflect the bushings. The resulting track position, camber and toe feed the next contact. The model constrains the links to the wheel plane. It does not create a separate rigid body for every arm.

The existing contact forces transfer load during braking and cornering. The brush tyre's yaw assistance fades under power as the driver countersteers a rear slide. Front drive retains more assistance. Lifting the throttle or steering back restores it.

The [driver input mapping](../src/game/pad_map.h) applies the selected dead zone and response curve once. At the default 16% dead zone a 20% deflection reaches the rack. The [steering limit](../src/engine/car_steering.h) uses stick position for an analogue controller and hold time for a key. A steady stick keeps the same target at constant speed and slip.

Each driven car stores the latest steering request. At the start of every 120 Hz physics tick, the [solver](../src/engine/cage_car.cpp) measures the chassis velocity in the car's local axes and updates the limit. The peak slip angle for the front tyre is calculated once per car setup. The [rack](../src/engine/car_response.h) integrates the return to centre, travel in the other direction and any time spent at the target. The tyres use the mean command for that tick. The wheel transforms and vehicle state use the final angle. Direct steering commands from parking or race control cancel the driver's request. The rigid vehicle and legacy handling options retain their frame-based steering.

[Wheel condition](../src/engine/wheel_history.h) follows the car through parking and ownership changes. Dissipated slip work heats and wears the tread. On paved surfaces the weather's wetness and rain approximate the water film. Speed, tread wear, pressure and load determine the loss of grip. The game has no per-puddle water depth measurement. A puncture or blowout lowers the rolling radius progressively.

[Corner damage](../src/engine/car_corner.h) tracks the upper and lower arms, steering link and damper separately. A pulled shaft removes its torque path. A torn hose drains the diagonal brake circuit. A pinched gearbox loses upper ratios before it loses all drive. The motor's existing share of the core mass moves against the remaining mounts within a travel stop. Spring and damping impulses return to the cradle.

## Shifting and wheel damage

The automatic gearbox compares driven wheel speed with road speed before an upshift. Each connected shaft contributes according to its tyre's rolling radius. Wheelspin alone cannot trigger a shift. An automatic change starts on a physics tick boundary. Opening the clutch lets the flywheel coast independently. As the clutch closes, a limited torque brings the wheels and crank back into sync.

The [damage model](../src/engine/car_damage.cpp) estimates wheel clearance from the relative displacement of the upper and lower rails, hub bend and lateral suspension travel. It also samples the [dented panel](../src/engine/car_panel_field.h) at the crown and two shoulders of each tyre. Inward folds can rub a tyre even with straight rails. Removing a front wing removes its rubbing load. These samples approximate clearance without testing the entire tyre against the rendered mesh.

A bent arch resists wheel rotation more during compression and steering. The work it removes heats the outer tread and wears the tyre. Brake heat uses only the share taken by the brakes. A locked tyre can still heat up from sliding on the road. Once a tyre bursts, falling pressure reduces grip and rolling radius and increases rolling resistance. A rebuilt vehicle starts from the saved pressure.

## Kerbs, wheel openings and bent rims

The [rolling contact](../src/engine/car_kerb.h) looks for a discontinuity in the direction of wheel travel. It takes one extra road sample on flat ground and narrows down a possible step with seven more samples. The suspension follows the circular profile of the tyre around the upper edge. Its rise over each substep sets both the suspension load and the resistance to climbing. This works in reverse and while dropping off a ledge. Sideways strikes still use the trip model. A narrow obstacle between the two initial ray positions can be missed.

On a hard climb a share of the work dissipated in compression can damage the hub. A low-pressure tyre has less space to absorb the edge before it pinches against the rim. [Rim runout](../src/engine/car_runout.h) changes the radius, camber and toe once per revolution. Normal load acts through the changing contact arm. The mesh rotates with the same wobble, including on remote wheels. The phase follows local wheel rotation.

The [wheel opening](../src/engine/car_wheelhouse.h) follows two points on the body at hub height. When the opening closes the tyre resists further compression, then the rim carries more of the load. The two edges receive opposite impulses. A deep fold pushes the hub towards the cabin and can damage a control arm, brake hose or drive shaft. As one wheel loses height, the support moment shifts from the chassis rails towards the ground contacts. This keeps a loaded rail outside the remaining footprint from rocking the car upwards.

Reading a permanent dent clears the pending shape update. The chassis keeps evaluating suspension mounts and wheel clearance. When a parked car is rebuilt, each joint retains the greater damage from the saved wheel and the restored body. A tyre change leaves broken links in place.

## Lock-ups and brake fade

The [tread profile](../src/engine/flat_spot.h) divides each tyre into twelve sectors. A lock-up wears the sector touching the road. A later skid can deepen that spot or cut another one. The solver interpolates the loss of radius between neighbouring sectors as the wheel turns. This varies the suspension load and the steering torque. Airborne wheels keep rotating without acquiring new skid marks.

Disc heat follows each wheel when a local driver changes cars. Above 410 °C the brakes progressively lose torque, reaching 52% of their cold torque at 710 °C. These thresholds are game tuning. Sleeping cars cool and leaking lines lose fluid even when the mechanical solver is idle. Changing tyres removes the worn tread and keeps the heat in the brakes.

The player, active crash partners and race opponents use the same wheel motion data. Opponents retain their wheel wear, alignment damage and punctures when a driver gets out on either circuit.

## Hard landings and repairs

The [landing rule](../src/engine/car_landing.h) measures speed into the road at each suspension mount. Above 8.5 m/s, the fraction of kinetic energy beyond that allowance weights the remaining compression past the hard stop. The solver multiplies this distance by the wheel load after anti-roll transfer. A wheel held against the stop, extending on rebound or missing altogether contributes no work.

The [strut](../src/engine/car_corner.h) loses a fraction of its remaining damping capacity with each overload. Its energy budget scales with static load, travel and tyre radius. Repeated hard landings make the body bounce more. The existing landing checks still handle wheel strength, alignment and detachment. Strut damage travels in the existing wheel history.

On Northbank the tyre rows show the [most serious mechanical fault](../src/engine/car_service.h) on each wheel from 20% damage. The repair estimate includes those faults and floor damage. **Repair** preserves the current tyres, including punctures. **Tyres** leaves suspension faults in place. **Full** restores both. All three keep the heat in the brake discs. A sleeping car with an active race setup cools towards its selected cold tyre pressure.

The [circuit driver](../src/game/race.h) follows the pit lane past the wall, aims for 16 m/s on a clear exit and queues behind slower cars. It rejoins the racing line at the end of the taper. This affects computer steering only.

## Shape and contact

The four longitudinal rails have six [bending joints](../src/engine/car_crash_members.h) each. A joint measures the change in direction between neighbouring sections relative to the factory shape. It resists further bending under load and weakens the adjacent sections in compression as a kink develops. The resistance falls away as the bay packs solid. A parked or reloaded car retains its bends through the saved node positions.

The [frame](../src/engine/cage_car.cpp) retains its 32 structural points and 160 beams. The [outer panels](../src/engine/car_lattice.h) add 160 points, 580 links and 160 supports. Each point moves along its local normal, giving 192 frame and panel points and 900 connections on the standard body. The core masses are separate. The panels share the frame's mass budget and react to contact work. They do not add another car's worth of inertia.

The cabin and sills resist indentation more strongly than the ends. Narrow obstacles such as tree trunks can press into the metal between the rails. Wide walls load the backing structure. Local strain can yield a connection or tear it. The renderer uses the deepest impressions to displace vertices, adjust normals, scuff paint and pull apart weakened seams. The existing piece health, hinge and debris systems handle complete separation. Contact at an offset nose follows the exposed corner from first touch. In a rear impact against a blocked car, the load transfers toward the sill and tapers as the rear axle unloads.

For offset rear impacts, the contact normal turns outward by up to 15 degrees to approximate the curved ends of a bumper. This adjustment fades as the side of the car takes the load. A heavy rear guard has 31 mm of compression travel. Beyond that point, the solver separates the bodies according to their masses without adding rebound speed.

Each impact distributes work between adjacent panel points. An oblique corner strike can span two faces. A diagonal door strike reaches the bumper only in the end bay. The solver reads panel depth with the same weights that distribute the work. On a roof landing the upper sheet can cave in against its supports. At a crossing, the sill limits overlap once a striking nose has pushed past the recessed door.

When a car tilts or slides across a second rail, the [edge tests](../src/engine/car_edge_sweep.h) include crossings between projected edges. The solver retains the direction of the contact on both cars through a short gap. The overlap in the test report is the largest depth measured by the collision solver before its position correction. It does not measure rendered mesh overlap or cabin crush.

## Saves and multiplayer

The [vehicle save](../src/engine/live_damage.h) keeps all four wheels and the ten deepest permanent impressions at millimetre precision. Version 2 of the wheel record adds shoulder and carcass temperatures, disc heat and the position and depth of worn tread sectors. Version 1 records load with the original wheel fields. Older records ending at the gearbox load with fresh wheels. Rebuilding the car starts the panel springs at rest.

Use protocol **65** on the host, server and clients. Damage format 9 carries tyre shoulder and carcass temperatures and the deepest flat spot within the existing 512-byte limit. The decoder still reads formats 2 through 8. Disc heat and the individual skid positions stay local. Remote wheels use the pressure and suspension damage in the latest sample to estimate hub height. A detached part waits up to 100 ms for both its release pose and velocity. Each machine simulates the flight locally. When the part sleeps, the car's owner sends its resting transform and repeats it when another player joins.

Guardrail posts and lamp bases accumulate damage from impacts. PropBreak sources 9 and 10 carry the absolute displacement or damage in 5 mm or half-percent increments. Repeated and reordered messages keep the largest value. The same records travel in the late-join snapshot. Two simultaneous strikes on the same support can merge into one maximum. The host publishes the resting transform of fallen props it simulates using sources 17 through 23.

## Reproducing the checks

Use `--tests=railbend,crossing,fleetstructure,carreview` to check bending forces, panel contact, all 92 arches, crossing traffic, roof drops, narrow obstacles and replay timing. In solo driving, press **F5** for replay, **Home** to jump to the recorded impact, **Space** to pause or play and **Left** or **Right** to step one sample. The orange line marks the first sharp velocity change. With no impact in the clip, **Home** returns to the start.

Use `--tests=strut,car_landing,pitexit` for the wheel pads, race jumps, rebound, repairs and pit exit. The pads isolate the wheels from body contact. The 23 models each run with all wheels at 5 and 15 m/s down and again at 15 m/s with the front left wheel removed. The live Jeep test used `VIBE_TEST_LAND=450,kicker,100;drop2,50;drop9,50` with `VIBE_TEST_JEEP=0,0`. The jump and two-metre drop left all four struts intact. The nine-metre drop took 44–51% of the damping at individual wheels.

Use `--tests=steering,pad,response` to check the controller mapping, keyboard hold time, steering through centre and mirrored lane changes and slaloms. The [driving tests](../tests/car_dynamics_cases.inl) vary how often the driver updates the steering while the physics simulation runs at 120 Hz.

Use the repository build wrapper with `--tests=drivex,arch,shift` for saves, wheel and panel damage, braking, shifting, release timing, roadside supports, 50 physics handovers and repeated tow-yard fleet changes. The arch checks compare the same vehicle coasting at 18 m/s with and without a fold at the front left wheel. Use `[.drivexfleet]` on the test binary for the longer comparison. It loads all 23 bodies and runs a jeep into each one at 30, 60, 100 and 150 km/h with and without a wall and with the local panels on and off. The comparison disables only the additional panel dynamics.

The `[squeeze]` and `[offsetimpact]` checks cover rear lift and repeated impacts. The `[softfleet]` check compares the actual hub position with the decoded remote one. Use `[.skinbench]` to time a 120 Hz physics tick with one, two, four or eight cars. Times exclude rendering and networking.

## Comparing fleet impacts

Run `--tests=tilted,kerbroll,runout,wheelhouse,shapeexport,handover,carreview` for focused checks. The longer tests are opt-in. The [impact map](../tests/car_impact_map.inl) runs each ordered pairing through 18 headings and offsets at each of 24, 36 and 14 m/s. Set `VIBE_IMPACT_PACE=9` to move the target along its heading at 9 m/s. The run-up compensates for that motion. Both vehicles use brush tyres by default. Set `VIBE_IMPACT_TYRE=0` for the original tyre model. With no range setting only the first crossing runs.

In PowerShell, from the repository root with a built test executable, use

```powershell
$env:VIBE_IMPACT_RANGE='0,54'
& ./build/tests/vibe_tests.exe '[.impactmap]' > ./build/current.log
& ./tools/dev/impact_report.ps1 -Current ./build/current.log -Output ./build/impacts.html
```

Add `-Baseline ./build/previous.log` to compare matching cases or open [the template](../tools/dev/impact_map.html) and select the logs. Each square shows the largest selected reading for one ordered pair. The buttons below the map compare individual cases with the same speed, tyre, heading and offset. The 120 mm flag helps find unusual overlaps. The focused tests have their own limits. Select a cell to reproduce one combination with `VIBE_IMPACT_PAIR` and `VIBE_IMPACT_RANGE`. Add `VIBE_IMPACT_TRACE=1` for per-tick contact details. Clear these variables before a new full run.

| Test filter | What it exercises |
| --- | --- |
| `[.kerbmap]` | Four speeds, heights and arrival phases on both tyre models. Set `VIBE_KERB_REVERSE=1` or `VIBE_KERB_PSI` from 25 to 34. |
| `[.archmap]` | Front and rear wall impacts at three angles and six speeds. Tracks hub damage and pressure on the struck axle and damage on the other axle. |
| `[.shapemap]` | Pairs identical cars for six seconds after launch. Only one exports dents, every tick or every fourth tick. |
| `[.parkmap]` | Rebuilds a wreck on level ground from its last dent and wheel history. Checks the first three seconds at rest, including any tipping on collapsed supports. |

## Measurements on 2026-12-19

These are repeatable game scenarios. The structure, tyre and failure thresholds have no calibration against instrumented crash tests.

The collision sweep crossed all 529 ordered vehicle pairs with 54 configurations per tyre and target speed. Each of the 114,264 current runs registered a collision impulse, stayed finite and completed without a solver reset. The original build was measured with stationary targets and the original tyres only. Use that row for a direct comparison.

| Tyres and target speed | Impacts | 95th percentile overlap | Largest overlap | Above 120 mm |
| --- | ---: | ---: | ---: | ---: |
| Before changes, original, stationary | 28,566 | 76.4 mm | 1,918.7 mm | 659 |
| Original, stationary | 28,566 | 70.6 mm | 126.2 mm | 9 |
| Brush, stationary | 28,566 | 70.4 mm | 126.6 mm | 7 |
| Original, 9 m/s | 28,566 | 73.1 mm | 127.1 mm | 15 |
| Brush, 9 m/s | 28,566 | 72.9 mm | 137.4 mm | 17 |

The largest remaining overlap was the Apex8 striking the muscle car at 14 m/s, with the target moving at 9 m/s on a 165° heading and a −0.75 m offset. Reproduce it with brush tyres, `VIBE_IMPACT_PACE=9`, `VIBE_IMPACT_RANGE=51,1` and `VIBE_IMPACT_PAIR=21,2`. Some individual cases deteriorated even as the fleet totals improved. Replaying all 48 current cases above 120 mm with the shared test executable reproduced every reported field.

One local `[.skinbench]` run timed 840 physics ticks per group. With one, two, four and eight active cars the respective 95th percentiles were 0.116, 0.405, 0.957 and 2.002 ms. The 99th percentiles were 0.130, 0.444, 1.270 and 2.215 ms. These timings exclude the renderer, audio and networking.

| Scenario | Result |
| --- | --- |
| 12 cm step at 5 m/s, 23 models, both tyre models and four arrival phases | Mean largest single-tick change in suspension travel fell from 109 to 28 mm. The highest ratio of energy to launch energy went from 1.1902 to 0.9998. |
| 18 cm step at 36 m/s, 184 runs per pressure | Mean peak damage at the leading hub was 38% at 25 psi and 30% at 34 psi. The far axle was undamaged before the centre crossed the edge. |
| Front, rear and angled wall impacts, 828 runs | None of the 138 impacts at 5 m/s bent a hub. At 34 m/s, 114 of 138 impacts bent at least one near hub by more than 10%. No hub on the far axle registered a bend. |
| Same wall impact and steering with and without reading dents | All 1,104 pairs followed identical trajectories for six seconds. Before the fix, 988 pairs diverged and 68 separated by more than 10 cm. |
| Rebuilding a parked wreck after a wall impact, 1,380 runs | Largest upward motion was 66 mm. In the 42 m/s offset case the roller tipped onto its side after losing support. Its centre moved 1.83 m horizontally, down from 10.51 m. |
| Roller at 36 m/s meeting a tipper at 9 m/s, opposite headings with a 70 cm offset | The tipped vehicle met the tipper again on its side. Tracking the exposed corner lowered the peak reported overlap from 278 to 63 mm and the total position correction from 232 to 103 mm. |

## Measurements on 2026-12-18

The `[stint]` tests start each fleet chassis at 22 m/s with either 24 °C or 730 °C discs. At 40% pedal for half a second, the cars with hot brakes retained 0.88 to 1.59 m/s more speed. This comparison uses the test rig's mass-scaled brake torque. In a separate saloon run at 28 m/s, one second at full brake cut a 3.40 mm flat spot with ABS off. ABS prevented lock-up damage in the same run.

The front left arch test moved the lower rail inward by 48% of the tyre radius. After half a second of coasting, the 23 cars lost an additional 0.15 to 0.28 m/s compared with their undamaged runs. The test isolates rubbing by leaving the other suspension settings unchanged.

All 368 rear impacts finished without a solver reset. Across 184 runs with the local panels active, sampled overlap before correction averaged 3.99 cm and peaked at 8.66 cm. The 69 crossing tests peaked at 6.3 cm. In the four-car test with a truck pushing a saloon and sports car into a bus, peak overlap was 5.1 cm. These are simulation results.

The `[.crashlab]` sweep ran all 529 ordered frontal pairings at 70 m/s closing speed. Every pair had one host decision. The largest sampled overlap was 8.97 cm. Open the generated `build/trshot/crashlab.html` to step through the deformations in 25 ms increments. Pink rings mark changes of at least four degrees in the rail angles relative to the opening frame. The viewer measures angles in three dimensions before projecting the chassis onto the screen.

The live offset collision at 32.1 m/s closing speed produced a 198-sample replay. At 67 ms after the marker the Jeep's recorded 14.05 m/s agreed with the 51 km/h on the replay timeline. The impact marker is a velocity and damage estimate with frame-level timing.

The active vehicle benchmark ran 840 measured ticks per row on a shared machine. These figures cover the solver alone. The whole game has 8.33 ms per physics tick at 120 Hz.

| Active cars | Mean per tick | 95th percentile | 99th percentile |
|---:|---:|---:|---:|
| 1 | 0.140 ms | 0.142 ms | 0.144 ms |
| 2 | 0.321 ms | 0.520 ms | 0.574 ms |
| 4 | 0.852 ms | 1.275 ms | 1.447 ms |
| 8 | 2.099 ms | 2.813 ms | 3.105 ms |

## Measurements on 2026-12-17

At 100 km/h the saloon moved 3.072 m sideways in a three-second rightward lane change at all three input rates (30, 60 and 120 Hz). The quicker slalom previously ended 11.6 cm apart at 30 and 120 Hz. Both manoeuvres now match within 0.1 mm at the finish, with identical steering angles on all 360 ticks. The same checks pass with steering reversed. The test changes input on ticks shared by all three rates. Real input can still arrive between samples.

A separate in-game run with a scripted controller at 40 km/h confirmed that 16% stick travel left the wheel centred and 20% moved it in both directions. The jeep kept all four wheels in contact through steering and braking.

The 100 km/h braking check used the saloon on the brush tyre and measured the distance to 0.35 m/s. Dry pavement took 42.18 m, a full water film 48.98 m, the same film with 75% wear 78.70 m and a drained circuit on dry pavement 79.45 m. These are simulation results for this tune.

The 336 rear impacts completed without a solver reset. With the panels active, peak sampled overlap averaged 4.02 cm and reached 8.24 cm. The separate `[.crashlab]` sweep of 441 ordered pairs produced one host decision per pair and reached 9.29 cm. These are sampled contact depths before solver correction.

| Active cars | Mean per tick | 95th percentile | 99th percentile |
|---:|---:|---:|---:|
| 1 | 0.119 ms | 0.138 ms | 0.164 ms |
| 2 | 0.323 ms | 0.438 ms | 0.519 ms |
| 4 | 0.802 ms | 1.163 ms | 1.451 ms |
| 8 | 2.279 ms | 2.968 ms | 3.284 ms |

The benchmark measured 840 ticks per row on a shared development machine with other processes running. The 120 Hz budget is 8.33 ms for the whole physics tick.

The [two-driver check](vehicle_crash_review.md) ran on one PC with 55 ms of simulated delay and 8% packet loss. Both logs recorded the same contact tick, 20.63 m/s closing speed and impulse. The [trace comparison](../tools/dev/car_truth.pl) measured 3 cm mean and 9 cm worst position error over 90 samples above 20 m/s. The client received the host's resting transforms for a reflector and a lamp post. A separate late join also restored an already fallen lamp.
