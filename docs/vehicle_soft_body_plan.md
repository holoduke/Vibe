# Vehicle soft-body simulation

Plan for Vibe, 15 December 2026. See the [first two-car test and fleet review](vehicle_crash_review.md) for implemented scope, measurements and open issues.

## What the player should see

Rear-end a slow car and its boot folds while both cars move forward. Clip a corner and the cars turn around the contact. Hit a wheel and its suspension can bend, leaving that car pulling to one side. A car pushed into a third car, a wall or a kerb keeps responding to those contacts. Damage survives separation, another impact, getting into the wreck and streaming it back in.

**Every car in a player collision gets the same structural physics.** This includes a parked car, traffic striking the player, a gentle bump and every subsequent car involved in the pile-up. Unrelated traffic keeps its current movement model. Proximity alone never starts a soft-body solve.

## Starting point

- `src/engine/cage_car.{h,cpp}` already simulates the driven car with mass nodes, deformable beams, suspension, tyre forces and an XPBD constraint solver. Keep its fixed substep and driving behaviour as the baseline.
- `src/engine/physics_world.cpp` currently feeds the cage an `OtherBody` for each active target. It moves on a horizontal plane with separate tilt. `Car::crush_and_hold` and `crumple.h` determine how far the two ends fold.
- `src/engine/vk_engine/jeep.cpp` coordinates handover, damage and traffic. Its optional second cage receives a copied push. That cannot feed the struck car's structural resistance back into the same impact. Replace this path for active pairs.
- `src/engine/car_damage.{h,cpp}` already binds the mesh to the cage. Preserve that investment. The previous attempt to add end nodes changed inertia, destabilised stiff beams and increased landing damage. See the crash rounds in [the architecture notes](ARCHITECTURE.md).

## When to pay for full physics

| State | Work | Transition |
|---|---|---|
| Ordinary traffic | Existing AI, movement and cheap collision bounds. Share immutable model data. | A swept bound from an active vehicle reaches this car. |
| Candidate | Predict contact using both velocities, rotation margins and height. Reserve pooled storage and prepare wheel ground samples. No beam stepping. | Activate before the first predicted contact. Release on a miss. |
| Active | Simulate both structures, wheels and ground contacts together. AI can supply controls but cannot overwrite pose. | Keep the vehicle active through secondary hits, sliding, flight, rolling and sustained contact. |
| Recovering | Check stable support, low vibration, separation and future contacts. | Hand a drivable car back at its actual velocity and heading. Put a settled wreck to sleep in place. |
| Sleeping or streamed out | Retain permanent deformation, broken links, part state, wheel alignment and a deformed collision proxy. | Restore that state on a new approach or when someone enters. |

Use the existing nearby-car query or a spatial index. Sweep over the next two physics ticks initially, with a conservative margin for rotation and acceleration. Run the same check from every newly activated car until no imminent contacts remain. Recheck after large velocity changes within a tick. If a collision appears too late, advance to time of impact, activate there and solve the remainder together. A slow squeeze at a traffic light must work even below the current 1.1 m/s handover threshold.

Track cars by stable identity and generation. Seed each node with the current translation, rotation and velocity at that point, including angular motion. Restore tyre spin, suspension compression, controls and existing damage. On release, transfer those quantities back once. Keep the player vehicle active. A moving car can return to traffic after a stable, contact-free interval. A wreck cannot resume its route just because a timer expired.

## Implementation order

### 1. Prove a two-car solve on the existing cages

Start with a headless pair of saloons on flat ground. Extract the stages of `Car::substep` so one coordinator advances both cars on the same clock. Predict all node positions, generate contacts, iterate internal and contact constraints together, then update velocities, friction, plastic deformation and damage. Process each unordered pair once. Give both structures equal and opposite impulses at the shared contact. Keep separation of pre-existing overlap out of kinetic energy.

Use the current cage topology and tyre model. Disable the plate impulse, artificial ramp, independent tilt, footprint dent and one-shot damage impulse for this pair only. Keep the existing path available for comparison. Add a test that swaps the player and target labels without changing physical initial conditions. Both runs must agree.

**Exit check** — Both cars bend, both suspend and rotate freely, and a stationary car is never a wall for the first frame. Compare before and after at the same speed, mass, heading and offset. Preserve the existing single-car handling tests.

### 2. Bring the pair into live traffic

Add a vehicle manager at the physics boundary. It owns active cars, reusable scratch buffers and groups of vehicles connected by contacts. Start with one player and one NPC, then add parked cars, player-as-target cases, and three or more cars. Keep Jolt queries for the environment. Filter duplicate car proxies out of the active pair's contact path while retaining queries for pedestrians and other world systems.

Implement the state transitions above. Keep the traffic reservation and stable car identity while physics owns motion. Prevent AI steering corrections, lane snapping and old push events from moving the body twice. Restore traffic control smoothly when safe. Wake a parked wreck before a second collision. Enable instrumentation for activation latency, active cars, pairs, contacts and CPU time.

**Exit check** — Demonstrate a moving rear-end impact, a player stopped in traffic struck from behind, a near miss, a parked car pushed into a wall and a three-car pile-up. A near miss must leave no persistent simulation or damage. No duplicate impulses, missing initial hits or jumps at handover.

### 3. Make contact follow the deformed body

Build collision triangles from the live structural nodes. Start with vertex–triangle and edge–edge contacts, using swept tests for fast motion. Distribute forces back to the contributing nodes by contact weights. Refresh contact features during the solve and discard stale ones. Use the same surface for vehicle contact and measured penetration. Add self-contact for non-adjacent panels where folding would otherwise invert the shell. Include wheel, underbody, roof and narrow-object contacts.

**Exit check** — No tunnelling or artificial launch in the fast and offset cases. Measure visible intersections separately from node penetration. Reproduce the current 0.65 m offset jeep–roadster case, which showed about 12 cm of transient visual overlap even when the physics probe read zero.

### 4. Replace generic crush with vehicle structure

Define per-model mass locations, beam groups, compression and tension behaviour, permanent yield, buckling, fracture and attachment strength. Start with bumper beams, front and rear rails, sills, pillars, roof, firewall and cabin. Add jointed suspension links, wheel hubs, steering links, deformable tyres, drivetrain mounts and breakable panels. Feed alignment, steering and drive losses from the actual failed parts.

Calibrate one saloon before extending to the jeep, roadster, van and heavy vehicles. Preserve total mass, centre of mass, axle loads and all three moments of inertia when adding nodes. Validate the existing 8-bit node indices, four-corners-per-station assumptions, skin bindings and damage format before increasing mesh density. Remove prescribed crush depths from the new path as structural tests pass. Paint and scratches remain cosmetic.

**Exit check** — A repeat hit acts on the folded structure. A corner impact leaves the far side comparatively intact. A bent mount affects handling. Normal driving and landings do not detach parts. The visible mesh follows the same damage used in the next collision.

### 5. Ship at open-world scale

Run independent contact groups on separate workers with stable ordering within each group. Reuse prepared model templates and preallocated memory. Sleep settled groups. Under load, discard speculative preparation for distant candidates first, then defer cosmetic work. Never substitute a fixed wall for an active collision partner. Measure pathological pile-ups and establish the supported scale before enabling the feature by default.

For multiplayer, assign a single authority to each connected crash group before contact. Replicate timestamped motion, persistent deformation and broken attachments, with periodic correction snapshots. Handle ownership changes, late join and packet loss. Version the damage payload and protocol when formats change. Validate offline first, then host/client play. Keep a rollback switch until both paths are verified.

## Proposed verification targets

These are engineering targets to validate on the development machine. They are not measurements of the new solver.

| Check | Initial acceptance target |
|---|---|
| Normal traffic | Zero full NPC solves with no imminent or active crash. At most 0.2 ms added p95 CPU time per 120 Hz tick on the same busy route. |
| Active crash | Target 2 ms p95 total vehicle physics per tick for two cars and 4 ms for four. Record p99, worst tick, activation time, memory and missed ticks for 2, 4, 8 and 16 cars. |
| Physical consistency | In an isolated test with external forces disabled, linear momentum error below 1% and no unexplained energy increase above 1%. Track angular momentum and energy lost to plastic work and friction separately. |
| Contact | No pass-through. Target residual physical penetration below 2 cm and visible intersection below 5 cm after the contact solve. Report the worst frame as well as the final pose. |
| Stability | No invalid values, emergency resets, spontaneous motion at rest or rollover in ordinary level-road rear impacts. Preserve a demonstrable kerb-induced rollover and free roof landing. |
| Handling | Retain the current driving, braking, turning and landing tests. Compare before and after at 30, 60 and 120 rendered frames per second with the same physics clock. |

Run centered and offset impacts on both sides at 5, 15, 30, 60 and 90 km/h relative speed. Include different masses, bumper heights, vehicle headings, moving targets, a low-speed sustained push and a second hit on an existing dent. Add head-on, side, glancing, pole, barrier, ditch and pile-up cases. Keep repeatable inputs, slow-motion views, contact traces and performance captures for each release candidate.

## First deliverable

One opt-in, offline two-car crash on a straight road with both cars using the existing node-and-beam chassis, live wheel forces and shared contacts. Record a side-by-side replay, force and energy traces, a role-swap test, and a busy-road profile showing zero unrelated NPC cages stepping. Use these results to decide the contact resolution and structural detail the CPU budget can support.
