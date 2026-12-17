# Vehicle dynamics and crash checks

Updated 2026-12-17. This covers the cage solver used for the driven car and active crash partners. Traffic outside that group keeps its cheaper motion model.

## From the road to the chassis

Each [upright](../src/engine/car_suspension.h) follows two unequal control arms and a steering link. Vertical travel sets the arm arcs. The lateral tyre load and its moment at the upright deflect the bushings. The resulting track position, camber and toe feed the next contact. The model constrains the links to the wheel plane. It does not create a separate rigid body for every arm.

The existing contact forces transfer load during braking and cornering. The brush tyre's yaw assistance fades under power as the driver countersteers a rear slide. Front drive retains more assistance. Lifting the throttle or steering back restores it.

The [driver input mapping](../src/game/pad_map.h) applies the selected dead zone and response curve once. At the default 16% dead zone a 20% deflection reaches the rack. The [steering limit](../src/engine/car_steering.h) uses stick position for an analogue controller and hold time for a key. A steady stick keeps the same target at constant speed and slip.

Each driven car stores the latest steering request. At the start of every 120 Hz physics tick, the [solver](../src/engine/cage_car.cpp) measures the chassis velocity in the car's local axes and updates the limit. The peak slip angle for the front tyre is calculated once per car setup. The [rack](../src/engine/car_response.h) integrates the return to centre, travel in the other direction and any time spent at the target. The tyres use the mean command for that tick. The wheel transforms and vehicle state use the final angle. Direct steering commands from parking or race control cancel the driver's request. The rigid vehicle and legacy handling options retain their frame-based steering.

[Wheel condition](../src/engine/wheel_history.h) follows the car through parking and ownership changes. Dissipated slip work heats and wears the tread. On paved surfaces the weather's wetness and rain approximate the water film. Speed, tread wear, pressure and load determine the loss of grip. The game has no per-puddle water depth measurement. A puncture or blowout lowers the rolling radius progressively.

[Corner damage](../src/engine/car_corner.h) tracks the upper and lower arms, steering link and damper separately. A pulled shaft removes its torque path. A torn hose drains the diagonal brake circuit. A pinched gearbox loses upper ratios before it loses all drive. The motor's existing share of the core mass moves against the remaining mounts within a travel stop. Spring and damping impulses return to the cradle.

## Shape and contact

The [frame](../src/engine/cage_car.cpp) retains its 32 structural points and 160 beams. The [outer panels](../src/engine/car_lattice.h) add 160 points, 580 links and 160 supports. Each point moves along its local normal, giving 192 frame and panel points and 900 connections on the standard body. The core masses are separate. The panels share the frame's mass budget and react to contact work. They do not add another car's worth of inertia.

The cabin and sills resist indentation more strongly than the ends. Narrow obstacles such as tree trunks can press into the metal between the rails. Wide walls load the backing structure. Local strain can yield a connection or tear it. The renderer uses the deepest impressions to displace vertices, adjust normals, scuff paint and pull apart weakened seams. The existing piece health, hinge and debris systems handle complete separation. Contact at an offset nose follows the exposed corner from first touch. In a rear impact against a blocked car, the load transfers toward the sill and tapers as the rear axle unloads.

## Saves and multiplayer

The length-delimited [vehicle save](../src/engine/live_damage.h) has a versioned extension for all four wheels and the ten deepest permanent impressions at millimetre precision. A legacy record ending at the gearbox loads with fresh wheels. Rebuilding the car starts the panel springs at rest. Vibration and the full transient joint state remain local.

Use protocol **64** on the host, server and clients. Damage format 8 carries quantised wheel state, lateral hub travel and impressions within the existing 512-byte limit. The decoder still reads formats 2 through 7. A detached part waits up to 100 ms for both its release pose and velocity. Each machine simulates the flight locally. When the part sleeps, the car's owner sends its resting transform and repeats it when another player joins.

Guardrail posts and lamp bases accumulate damage from impacts. PropBreak sources 9 and 10 carry the absolute displacement or damage in 5 mm or half-percent increments. Repeated and reordered messages keep the largest value. The same records travel in the late-join snapshot. Two simultaneous strikes on the same support can merge into one maximum. The host publishes the resting transform of fallen props it simulates using sources 17 through 23.

## Reproducing the checks

Use `--tests=steering,pad,response` to check the controller mapping, keyboard hold time, steering through centre and mirrored lane changes and slaloms. The [driving tests](../tests/car_dynamics_cases.inl) vary how often the driver updates the steering while the physics simulation runs at 120 Hz.

Use the repository build wrapper with `--tests=drivex` for saves, wheel and panel damage, braking, shifting, release timing, roadside supports, 50 physics handovers and repeated tow-yard fleet changes. Use `[.drivexfleet]` on the test binary for the longer comparison. It loads the actual 21 bodies and runs a jeep into each one at 30, 60, 100 and 150 km/h with and without a wall and with the local panels on and off. The comparison disables only the additional panel dynamics. It is not a replay of an older executable.

The `[squeeze]` and `[offsetimpact]` checks cover rear lift and repeated impacts. The `[softfleet]` check compares the actual hub position with the decoded remote one. Use `[.skinbench]` to time a 120 Hz physics tick with one, two, four or eight cars. Times exclude rendering and networking.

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
