# Vehicles

[Architecture overview](../ARCHITECTURE.md)

## Steering under braking

The [car solver](../../src/engine/cage_car.cpp) measures each wheel's
speed along its path, including the direction of travel in reverse.
It samples spin before drive and brake torque, then again after the road
and differential have acted. With a locked axle, the working brake can
slow both wheels even if the other brake has lost fluid.

Lifting off the pedal or disabling ABS clears the previous pressure cut
before torque is applied. This also covers airborne wheels, which skip
the road contact calculation. The `[trailbrake]` test brakes on a slippery
surface, removes ground contact and checks the release in the stint data.

The [ABS controller](../../src/engine/car_abs.h) eases service brake
pressure when a wheel starts slowing too quickly. Pressure returns as
the wheel spins back up. The correction accounts for brake torque,
wheel inertia and the length of the physics step. The handbrake has
its own torque and the driver can still switch ABS off at Northbank.

During a turn the front tyres give up some braking force for steering.
As the rack centres, they take on more of the braking again. The rear
tyres keep a lower slip target until their sideways motion subsides.
The tyre model still determines the total force each wheel can deliver.

The `[trailbrake]` test starts at 28 m/s, applies full braking, then
steers left or right after 150 ms. It measures lateral travel at one
second, residual yaw, sideslip and distance along the stopping path.
Compare with the straight stop on the same surface. A wider swerve can
use a longer path. Use `[splitbrake]` for uneven road grip and failed
hydraulic circuits, and `[car_hand]` for deliberate handbrake turns.

For a downhill stop in the estate, use the [Bruna replay](#bruna-descent)
with `VIBE_TEST_DRIVE=road:bruna:14:3071:2924` and 5900 frames. The
route covers 1167 m. At the higher 24 m/s setting the test driver can
hit the outside rail of the hairpin before reaching the braking area.

## Pavement and suspension

The road surface rises and dips gently in fixed places. Five waves run in
different directions, so the tyres on one axle can meet slightly different
heights and the rear tyres follow the front pair on the same line.
`shaders/pavement.glsl` supplies both the terrain shader and the CPU
heights used by the vehicle grid, race opponents and tyre contacts.

On public roads the waves have wavelengths of 8 to 37 m. Their amplitudes
sum to 32.5 mm, with most of the surface much closer to the base grade.
Northbank uses 68 percent of the amplitude and longer waves for race speeds.
The effect fades before the concrete kerbs. Bruna uses 65 percent of the
amplitude and leaves the coast junction and lookout level. Dirt, bridge
meshes and gravel beds retain their existing profiles. The highway builder
uses the original Bruna survey before the surface detail is applied, so
changing the bumps leaves the saved route intact.

The `[pavement]` tests measure suspension stroke and tyre contact in the
estate and Apex 8. The `[roadbake]` suite compares Northbank's ground and
tyre heights along the start straight. For an in-game comparison, use
`VIBE_TEST_CAR=9 VIBE_TEST_JEEP=1.65,9 VIBE_TEST_DRIVE=road:northbank/loop:38:680 VIBE_LOG_CAR_RIDE=1`.

## Bruna descent

The car carries a 2 m collision grid that moves as it drives. A grid edge
can present a different slope to the chassis and the tyres. On Mount Bruna
both now read the pavement height and grade from the same survey used to
draw the pass. The suspension follows this surface along its travel axis.
Paved contacts skip soil ruts.

This correction applies only to the car's own ground grid on the home map,
within the paved width and 20 cm of the full-weight survey. The slope is
measured across 32 cm. Steep banks, obstacles, other vehicles and ground
away from the pavement keep their normal collision response.

The `[bruna_drive]` test coasts the estate and SUV into the bend at
188 km/h. It replaces the ground grid during the approach, compares a
smooth grid with a synthetic 14 cm ridge and checks that a separate solid
barrier at the same spot still stops each car.

For a downhill replay use `VIBE_TEST_CAR=9 VIBE_TEST_JEEP=1,9` with
`VIBE_TEST_DRIVE=road:bruna:24:3071:2924 VIBE_NO_NPC=1`. A lower end
station selects the descent. The end station is exclusive. The test driver
holds the brake at the end so the log includes the largest change in
vertical speed. If a car suddenly launches on the pass, look for
`[bruna] takeoff` in the local game log. It records the car's position,
velocities before and after the step and the fastest closing contact
when one is available.

## Finding the cars

In single player open **Location** and choose **Northbank Circuit**. You
arrive facing the garages. The teal Apex 8 is in front of **06** and the
white Comet 27 GT is in front of **07**. The red Luma is on the apron near
07. Walk up to a car to drive it, or use the yellow circle to start a race.
**Dirt track paddock** and **Dirt track grid** serve a separate race.

Choose **The saddle** to see the Quill, Faro R and Mesa at the plane
spotters' viewpoint. For the Strada, choose **Launch site** and head to the
car park east of the office. These are starting positions. A car that was
driven away can be elsewhere.

The [Location list](../../levels/city/world/home.travel) sets the view direction
without moving the cars or changing the Northbank Cup entry circle. The
`[menu]` tests check that both garage positions fit the Northbank view.

## Bries and Storm

Home spawns one of each at the tower. [The two profiles](../../src/engine/coastal_vans.h)
place the vans on the west face of the first double row, 7.25 and 12.25 m north of
the lobby crossing. Both face the western aisle. The adjacent commuter row starts
at local x = 16 m. Keep these out of the traffic kinds, paint draws and equipment
fleet. Their player slots follow the existing cars so older slots keep their numbers.
Each has a normal network key, registration, entry pose and damage cage.

[The Blender exporter](../../tools/coastal_vans/make_vans.py) takes the standalone
Bries and Storm design files. The game ships the baked files in `assets/bries` and
`assets/storm`. Only one wheel mesh ships per car. Its visible face points along
positive X. The game flips it on the left. Body groups use the usual window, lamp,
panel, LOD and cache paths. The source triangle counts including the steering
wheel and four road wheels are 34,179 for Bries and 33,712 for Storm.

The cars use the regular vehicle solvers with [a fixed reduction and lift-off
torque](../../src/engine/electric_drive.h). Bries is road sprung. Storm has longer
travel and splits drive more evenly between axles. [The motor voice](../../src/engine/electric_motor.h)
follows shaft speed and pedal input. The low-speed pedestrian sound pulses in
reverse. WorldSound handles distance, Doppler, the cabin and fades. A parked
van needs no engine stream or combustion model warmup.

Run `bash tools/dev/bld.sh coastal --tests=coastal_vans` to check the placements,
actual meshes, tyre fit, drive, braking, reverse and generated audio.

## Cabin fires

A wreck's spreading fire becomes lethal to seated traffic NPCs at half cabin intensity. The same seat lookup handles an explosion, including a generated driver when only the passenger has a person record. Engine smoke alone leaves occupants unharmed.

The ragdoll obstacle pass checks the pelvis against the moving cabin. Fallen bodies inside accumulate permanent scorching over seven seconds at full flame. Removing a body or putting the fire out stops further exposure. The people shader uses the rest pose for soot and ash so the pattern follows the skin and clothing. Live saves append the exposure to each affected body record. Older records start at zero.

For a traffic check use `VIBE_TEST_CRASHFX="2:npccabin;13:npcout"` with `VIBE_NPC_CAM=driver,2.4,-88,1.42,1.02` and `VIBE_LOG_CORPSE_OBST=1`. The log records first exposure and full charring. The second event cools the nearest vehicle so its interior is visible. Use `2:npcfire` for the engine-only stage.

## Southside Auto Repair

Take the South Highway exit about 100 metres south of Fire and Rescue, towards the works depot. The wrench on the map marks the shop. Enter the yellow box, come to a stop and release the accelerator. The handbrake holds the car for four seconds while the display tracks service. Repairs are free. Drive straight out and follow the arrows back to the highway. Leaving early cancels service. The bay accepts either direction.

The workshop and parts counter use non-emissive metal roofs in both detail levels. `metal_roof` places the top of each collision box at the sheet surface, 7.23 m and 4.94 m above the apron respectively. Only the near mesh includes raised seams and folded edges. Reserve `sg_strip` for the illuminated trim on the signs and equipment.

The package origin at (1556, 61.8, 1925) is the centre of the lift. The road `south_garage/access` serves the workshop independently of emergency vehicles. Include [the complete package](../../levels/city/places/south_garage/place.pkg) under `levels/city/places/south_garage` in releases. Rebuild the near and far meshes and collision data with `blender -b --python-exit-code 1 --python tools/south_garage/make_garage.py` from the project root.

`engine/car_garage.h` checks the current driver, position, tilt, direction, pedal and speed. `jeep_tick` applies the normal damage reset and rebuilds the simulated vehicle at the same pose on completion. The car keeps its identity, paint and driver. The `garage` tests cover the approach, service interruption, repeat visits and collider clearance.

## Five road cars

These five models occupy existing bays that held duplicate cars. The Strada keeps the electronic lock on the second sports car. The Northbank race grid is unchanged.

| Model | Find it | Asset folder | Traffic class and engine sound |
| --- | --- | --- | --- |
| Veloce Strada | Launch site car park east of the office | `assets/strada` | `sportscar` |
| Miro Faro R | Plane spotters’ viewpoint, bay 1 | `assets/faro` | `hatchback` |
| Orlen Quill | Plane spotters’ viewpoint, bay 0 | `assets/quill` | `estate` |
| Arden Mesa | Plane spotters’ viewpoint, bay 3 | `assets/mesa` | `suv` |
| Veloce Luma | Northbank paddock, next to the race garages | `assets/luma` | `roadster` |

For a release, include `body.mesh`, `wheel.mesh`, `steering.mesh` and `car.json` in each of the five folders. Rebuild them from the repository root with Blender 5.3 using `blender -b --python-exit-code 1 --python tools/roadcars/build.py`. Append `-- faro` for one model. Set `ROADCAR_BLEND=1` to save editable Blender scenes in `tools/roadcars`.

`src/npc/car_kinds.h` maps appearance slots onto the existing twelve network classes. The moving and parked pools each lend a share of the matching class to the new body when its model is available. When a player takes a car, the transmitted appearance identifies the actual body borrowed from the pool. The handling and crash profiles use the model folder. Engine audio uses the corresponding class above.

The exporter writes `bonnet_rear_z` at the base of each windscreen. The engine uses that seam to measure and separate the bonnet. On the Strada and Luma, `deck_lid_y` locates the lid below the wing or roll hoops. Cars without these measurements retain automatic panel detection. The `roadcars` tests check the exported files, panel cuts and appearance mapping.

## Drivable fleet capacity

The starting vehicles, cars taken from traffic and vehicles kept by the tow yard share
255 slots. [The network and save formats](../../src/engine/net/net_state.h) use one byte
per slot, from 0 to 254. The value 255 is invalid. The yard stops adding vehicles when
eight slots remain so players can still take cars. Ambient traffic uses a separate pool.

Multiplayer requires protocol 70 on the host and all clients. The six passenger hint bits
can identify slots 0 through 62. Passengers in higher slots send only the full car key
for identification. When assigning keys to cars taken from traffic, each machine checks
earlier slots in order so that loading a save and joining a running game give the same keys.

## Number plates

The front is white and the rear amber. The road vehicle loader mounts each plate on a single body
panel after the damage cuts. [Mount coordinates](../../src/engine/car_plate.h) use the local body
frame, with positive Z at the rear. Add both mounts when adding a road vehicle. The shuttle uses
the same geometry. The circuit entrants, demolition racers and dedicated racing models have no
plates. The yellow course car and the road version of the sports car keep theirs.

The registration comes from the network vehicle key or the traffic agent ID, including on takeover.
The draw slot can therefore change without changing the plate. The plate material carries its serial
in the UV scale field and uses a separate UV strip for the rear. [The shader](../../shaders/car_plate.glsl)
draws the lettering and emblem, then filters them to the average face colour at a distance.

## Bus rear lamps

Both bus bodies have a raised rear window, a louvered motor hatch, vertical red tail lamps and a high stop light. Regenerate just the two bodies and lamp anchors with `blender -b --python tools/bus/make_bus.py -- --body-only`. The shelter and door assets stay untouched.

The drivable bus uses the normal vehicle lamp groups. The passenger shuttle uses `g_light_red`, `g_light_brake` and `g_light_rev`. Its signed speed drives the same brake filter as traffic. Opening the doors holds the stop lamps on. The white reversing lamps require backward motion with the doors closed. The [lamp tests](../../tests/test_car_lamps.cpp) check both meshes and the shuttle's light states.

## Firelight at night

[Firelight](../../src/engine/fire_light.h) blends slow swells with faster, irregular flares. Each source uses its own seed and elapsed seconds so a change of frame rate leaves the rhythm intact. The brightest flares shift toward yellow and lift the centre of the light. The fluid and particle emitters follow a smaller version of the same pulse. The beach torches and bowls use a gentler variation.

[Vehicle fires](../../src/engine/car_crashfx.h) share one light for the engine and burning fuel at the same vents. A spreading fire adds a separate light over the cabin. [Placement](../../src/engine/vk_engine/car_crashfx.cpp) follows the crushed body, engine location and airflow. Fires on the ground follow the burning patch, even when it leaves the smoke grid. Cooling and burnout reduce the light independently of any remaining smoke.

The local light list gives the fire nearby shadows and reflections on paint and pavement. With the light list disabled, the same pulse drives a diffuse glow. [Regression tests](../../tests/test_car_crashfx.cpp) cover the burn stages, brightness range, flicker smoothness and independent sources.

## Moving fire on wet roads

The [vehicle fire lights](../../src/engine/vk_engine/car_crashfx.cpp) follow the flow over the engine cover, including the motion of the vent as the vehicle turns. The [trail calculation](../../src/engine/fire_light.h) integrates relative wind with a 145 ms decay time. The offset is measured in world axes from the car and limited to 5.5 m. From 1 to 3.4 m of separation, up to 32% of each vent's linear RGB moves into a single, broader light under the trailing gas. This only happens while the fluid simulation carries the flames and the local light list is available.

On wet ground and mesh roads the [reflection width](../../shaders/fire_reflection.glsl) combines the slope variance of the surface with the apparent size of the flame. Close flames spread across the view, especially at grazing angles. Both roads use the fractional visibility from the direct lighting pass, so a car blocking part of the flame also cuts its reflection. The [shader tests](../../tests/test_light_vis_rule.cpp) exercise this width calculation directly.

## Shadows from flames

The [fire shadow shader](../../shaders/fire_shadow.glsl) samples the same luminous area that broadens the highlight on paint. The ground and mesh passes each use their own usual ray mask. Samples stay fixed relative to the flame so shadow edges follow its motion. Four rays test the core and outer flame. Where they disagree, nine more resolve partial cover. The sampled area shrinks to one ray between 18 and 32 m from the camera or 7 and 11 m from the source. Rays end 5 cm before the light so nearby bodywork can still block it.

The vehicle effects use a shared simulation clock with separate seeds for the engine and cabin. Changes in burn level from water, damage or network updates leave the flicker phase alone. Ground fires track [fuel removed by water](../../src/engine/gpu_particles.cpp) separately from elapsed plume time. The [particle test](../../tests/test_gpu_particles.cpp) checks the light and fuel supply through cooling and extinction.

## Head-on collisions between cars

The [vehicle solver](../../src/engine/cage_car.cpp) resolves the panels and
crossmembers of two opposing cars together. On a square hit it alternates
which corner loads first on successive substeps. Each side of the nose has
its own crush travel. As the outer section shortens by 26–48%, the next
section on that side yields more readily, then stiffens as the metal packs
down. This transfer only applies to a second section ahead of the vehicle's
bulkhead. An offset hit can leave the other rail nearly straight.

When the noses carry most of the normal impulse, the game places surface
marks on the original panels at the centre of pressure. Sound and debris
use the corresponding point on the moving cars. The strongest individual
contact still determines peak severity. Wheel and side hits keep their own
contact points when they dominate.

The `nosepair` tests compare damage, rebound and impact positions on the
saloon, jeep, Apex8 and Comet27. They use equal and opposite speeds, then
shift the second car 85 cm to either side. The `headon` tests also pair the
jeep with every vehicle at three closing speeds. The `.crashlab` test
writes the fleet replays to `build/trshot/crashlab.html`.

## Engine overheating and repair

A damaged [cooling system](../../src/engine/car_engine.h) loses fluid faster
under load. Airflow helps while coolant remains. Lifting in gear at speed
reduces combustion heat as engine speed stays above idle. An empty radiator
cannot keep up even at idle.

The amber **ENGINE HOT** warning marks a temporary torque reduction. Coasting
or switching off may restore that power. At **OVERHEATING** the engine starts
taking permanent damage. **LOW OIL PRESSURE** warns that the bearings are
wearing. Cooling leaves previous wear and crash damage in place. A parked
leak can empty the sump. Starting the motor dry cuts it out.
A shutdown from fluid loss alone skips the engine fire check unless oil
is still spilling. A severe direct impact can ignite the bay independently.

The speedometer and the Northbank race display share these warnings.
Repair and full service include the cooling system and driveline. Changing
tyres alone leaves those faults in place. Race opponents also lose torque
to excess heat, bearing wear and broken mounts.

[Live saves](../../src/engine/live_damage.h) use vehicle record version 3
when bearing, coupling or differential damage needs saving. Earlier records
still load. Fluids drain and the engine cools over parked time, including
time away from the game. The multiplayer packet format is unchanged.

Run the `thermaldrive` tests for lift-off recovery, sustained overheating,
parked oil loss and save compatibility. To see the first warning in the
saloon, use `VIBE_TEST_JEEP=0,0 VIBE_TEST_JEEP_AT=330,-331,1.5708
VIBE_TEST_CAR=2 VIBE_TEST_CAR_WALL=340,90,1` with the HUD visible.

## Engine bay and radiator damage

The [engine damage calculation](../../src/engine/car_engine_damage.h) measures
how far the ends of the lower rails and the motor mounts move towards the
support just behind the mounts.
The block spans the central third of the frame in this model. A full-width hit
loads both rails. A clipped corner transfers only part of its travel to the
block. A direct side strike can squeeze the mounts together, and a collapsed
deck can reach the block once the clearance above it runs out. The sports car,
bus and Apex8 use their rear supports. Engine health retains the deepest damage
as the frame springs back.

The front radiator spans two thirds of the frame on every model. A corner
impact can open a leak while the engine still runs at full power. Drips and
steam follow the more compressed side of the front crossmember. As the coolant
runs out, both the smoke volume and the particle fallback lose steam. Fire
takes priority over steam and stays at the engine.

When a static wall first loads the [cage](../../src/engine/cage_car.cpp) during
a physics step, the impact uses the approach speed perpendicular to the wall.
A predicted contact beyond the 3 cm contact margin needs a real load before
it can count as a hit. For hits
across the centre of either bumper, the first half metre of travel can grow
to 75 cm between 20 and 32 m/s, limited by the vehicle's crumple zone. A
narrow post or a clipped corner keeps the original limit. The
`baydamage` tests cover the gap to the wall, repeated contact, mirrored corner
hits across the fleet, mount compression, radiator location and steam.

On 20 December 2026, the saloon at `VIBE_TEST_JEEP_AT=330,-331,1.5708`
retained 100%, 42% and 0% immediate engine health for `VIBE_TEST_CAR_WALL`
launches at 30, 90 and 120 km/h respectively. The 90 km/h offset post left
92% health and steam at the left of the radiator. These readings precede
any later overheating or fire damage. The 120 km/h wall test recorded
32.3 m/s into the wall, up from 9.5 m/s when only the next step was sampled.

## Suspension after damage

When a ball joint fails, [wheel contact](../../src/engine/cage_car.cpp)
follows the lean of the upright, steering angle and wobble of the rim. A
tipped wheel still presents the full tread diameter to another car even
though the hub sits lower. Loss of tyre pressure reduces that diameter.
[Joint damage](../../src/engine/wheel_history.h) blends between the two
possible fold directions as both arms fail. Nearly equal damage cannot
flip the wheel from one stop to the other in one step.

A car riding on a tyre's shoulder loses grip for steering and braking.
The extra drag heats and wears the loaded shoulder in proportion to the
rotational energy removed there. A wheel in the air receives no sidewall
drag from the road. With a broken tie rod, the wheel trails its direction
of travel while loaded and the response reverses when backing up.

When one side of the suspension collapses, the remaining tyres carry
more of the load along the road normal. This limits the sideways push
from tilted struts as a damaged vehicle settles on level ground. Near
rest, bent mounts also receive this correction even with four inflated
tyres. When the chassis touches nothing, the frame solver preserves
the net momentum from the wheels and gravity as it flexes the beams.
Otherwise, rounding each node's movement on long vehicles can slowly
accelerate a parked wreck.

On a short strut, the tyre can compress farther than the bump stop.
With a damaged joint or damper near the stop, the solver finds the
tyre deflection and spring force together. Using the previous load
can make the wheel alternate between full compression and no load.
The bump stop resists motion while compressed and releases as it unloads.

A failed hub slides along the road as the shell leans. This keeps
lateral movement of the hub from pushing the tyre through the ground.
On a loaded shoulder, rolling the shell shifts pressure across the
tyre's width. The resulting moment opposes roll and is limited by the
vertical load and the available angular momentum.

The [wreckrest tests](../../tests/car_wheelhouse.inl) measure peak
speed and rotation from three through eight seconds after restoring
a wreck on level ground. They cover both tyre models, the pickup,
the Apex 8 and a road roller with both the standard test wheels and
the drivable model's half-drum dimensions and mass.

The `foldedhub` tests cover shoulder contact between two cars, alignment,
a loose steering joint and braking with a failed front arm. They also
compare a damaged tow truck on level ground and an 8% grade with both
tyre models.

The [wheel force calculation](../../src/engine/cage_car.cpp) retains passive resistance from the tyre, bushings and seals when a strut loses hydraulic damping. The lower limit is 20% of critical damping for the spring and its share of vehicle mass, capped at the original damper setting. A failed arm still reduces the support force. The limit applies only while a wheel is in contact. The damage itself persists.

The [upright](../../src/engine/car_suspension.h) takes up slack immediately on compression. A broken joint lets the wheel extend with a 25 ms time constant. This prevents a loose wheel from repeatedly dropping to full extension and then snapping back as the suspension measures its new position.

The `damagedride` tests in [test_car_hits.cpp](../../tests/test_car_hits.cpp) check a single compression across 23 vehicle models, the Apex 8 driving off Northbank's first rumble strip at 28 and 58 m/s, and a broken joint at three time steps. The existing `strut` and `runout` tests check that worn dampers still rebound harder and a bent rim still pulses.

## Fleet damage

The [vehicle loader](../../src/engine/vk_engine/jeep.cpp) gives each damage model the tyre
width and radius from its vehicle file, including the muscle car's larger rear wheels
and the refueller's twin rear tyres. Wheel strength and alignment fall off with
distance from the tread or sidewall of a cylinder along the axle. A strike alongside a
large wheel can now miss its sidewall even if it is close to the hub. Punctures use the
same geometry with a small tolerance. Wheel positions are in the undeformed body frame.

The [frame layout](../../src/engine/car_structure.h) puts the power unit at the rear of
the sports car, bus and Apex8. The other models use the front. The automatic fire rule
requires a strike in the engine end third with at least 24 m/s directed lengthwise into
that end. The contact patch must also reach the block within the crush travel.
A destroyed engine still carries a separate fire risk. Smoke, flames and
light follow the crushed deck over the engine. A low fuel tank sits forward of a rear
engine, behind the cabin on a front-engine vehicle.

Smouldering alone adds no mechanical damage. Once the first flames appear, the engine
health ceiling drops smoothly to zero over the eight seconds it takes the fire to grow.
The motor stops below 8% health and a spent fire cannot restart it. Water during growth
can save the engine. Because firefighting advances the visual clock to the fading stage,
the game keeps the remaining health ceiling in the high four bits of the flat tyre byte
in both saved cars and damage packets. Cooling cannot undo earlier mechanical damage.
Turbo thrust scales with available motor power. When the motor dies, the speedometer
keeps showing road speed, the rev arc empties and the display reads `ENGINE OUT`.

The [damage packet](../../src/engine/car_damage.cpp) stores mark positions in 25 mm
steps. When any mark would exceed the range, bit 6 of the window byte selects 50 mm
steps for height and bit 7 selects 62.5 mm steps for length. Each flag applies to one
axis across the packet. All six window bits and the packet size stay the same. Both
peers need the updated decoder to display extended positions correctly.

Run `bash tools/dev/bld.sh --tests=fleetdamage` for direct, glancing and missed wheel
hits, shots, engine-end impacts and damage packet checks on the fleet. In a staged
driving run, `VIBE_TEST_CRASHFX=1:engine` hits the selected vehicle's engine end.

## Repeated impacts and scrapes

The [impact history](../../src/engine/car_impact.h) tracks the loaded interval in the car's own frame for 0.30 seconds. On the same panel, gaps of up to 0.70 m allow for contact shifting between neighbouring cage points. A strike at the opposite wheel arch can therefore damage that wheel while the first impact is still active. When a contact widens to cover two previous strikes, the stronger peak sets the energy already absorbed. A moving contact can extend its interval without extending the timer.

[Surface marks](../../src/engine/car_damage.cpp) follow the measured width of a blow. Only the original impact adds a local fold. Further samples along the bumper or door scuff the paint. Sliding alone leaves the mounts intact. When the 24 marks are full, a scrape can replace lighter paint wear while the car retains its structural dents. The existing network packet carries these marks.

Run `--tests=repeatdamage,impactfaces,wallslide` to check repeated arch strikes, contact order, a travelling scrape and the visible paint after replication. For a live comparison, use the same saloon and launch speed with `VIBE_TEST_CAR_WALL=510,60,0` for the full wall and `VIBE_TEST_CAR_WALL=510,60,1` for the offset post.

## Skid marks

[Each wheel](../../src/engine/vk_engine/jeep.cpp) compares signed tread speed
with speed along its heading. Slip angle and sideways speed add scrub.
A rolling tyre can slip a few metres per second at high speed without
leaving a stripe. A locked wheel still marks at low speed. Rain reduces
rubber transfer. The rear axle uses its own tyre width where available.

[Stroke](../../src/engine/tyre_mark.h) accumulates distance per wheel.
A standing burnout leaves one footprint. A moving wheel lays a strip
every 40 cm or more. Losing contact ends the strip at its last slipping
point. A surface change or a step over 3 m starts another strip.
The [GPU decal store](../../src/engine/vk_engine/render/gpu_decals.cpp)
sends the distance at the strip centre in the seed and the two end
densities and sideways motion in the unused RGB tint channels.

[Road paint](../../src/engine/vk_engine/render/frame.cpp) goes on first
so skid marks cross white lines. Both renderers use the same
[tread profile](../../shaders/tyre_mark.glsl).
[The shader](../../shaders/gpu_decal_apply.comp) blends overlapping ends
by optical density. Its 8.5 cm margin matches `tyre_mark::kOverlap`.
The tread fades into a smear with sideways motion or distance from the
camera. Loose ground gets shallow ruts shaded with a raised shoulder.
The fallback strip renderer uses the same rubber deposit and width on
pavement. Tests are tagged `[tyremark]`.

## Roadside rocks

[Loose stones](../../src/engine/world_props.cpp) have their own marker
in the vegetation list. Walkers still use the round obstacle. The
[static cell](../../src/engine/physics_world.cpp) supplies a single shape
to both the wheels and the car body, so the nearby obstacle list skips
the original square bounds. The vegetation editor rebuilds the same
shape as initial placement. Trunks retain their existing colliders.

[Rock height](../../src/engine/road_rock.h) is measured above the stone's
placement height. A loose stone up to 18 cm high presents 24% of that
height to the physics world. The fraction increases smoothly to full
height at 55 cm. This approximates a stone pressing into the soil.
The mesh stays in place. Low stones have a spherical cap. A tall stone
has a round footprint and a steep face to catch the bumper. The flanks
of rock formations also allow a sliding scrape, while their triangle
geometry and top surfaces stay intact.

The `roadrock` cases in [test_car_hits.cpp](../../tests/test_car_hits.cpp)
use the collision boxes of the saloon, pickup and Apex 8. The car
coasts through contact. The checks cover a slow crossing, four stones
in a row, a medium stone, glancing contacts on both sides and a direct
strike. The same test can recreate the former square obstacle for
comparison.

## Slide recovery and wall impacts

[Spin recovery](../../src/engine/tyre_brush.cpp) accounts for the sideways force each tyre is already producing. Opposing forces at the two axles can correct yaw only while both axles have grip. If that leaves the car spinning, the [chassis](../../src/engine/cage_car.cpp) can brake a rolling wheel whose contact force opposes the spin. The controller checks the grip left after cornering, the driver's brake demand, ABS, heat fade and pressure in the diagonal circuit. The impulse slows the car, transfers load and heats the disc. The handbrake and burnout controls still leave the driver in charge of the slide.

With two wheels on a slippery shoulder, ABS reserves some lateral grip on the side that pulls the car off course. The rear tyres reserve a larger fraction as they unload under braking. The handbrake has a separate torque limit based on rear grip and vehicle mass. Both rear brakes together can request about 0.44 g of drag at the nominal wheel radius.

[Wall contacts](../../src/engine/car_impact.h) measure the loaded span across a bumper or along the side in the car's own frame. Strong contacts on the same plane set the endpoints. Repeated samples at one arch and weak scuffs farther down the side cannot move those endpoints. [Damage](../../src/engine/car_damage.cpp) uses the nearest point on that span for cage deformation, wheel damage, alignment, windows and panel mounts. A single post strike keeps a local footprint. The speed into the wall sets crush while speed along it can mark the paint.

When a racing rival loses its engine, the [driver](../../src/game/race.h) lifts off and brakes progressively. The damaged car stays in the simulation for at least 1.5 seconds and until it slows to 2 m/s. Recovery starts after five seconds even if another car keeps pushing it. That time counts toward the six-second repair penalty.

The `[gripreserve]` tests exercise both yaw directions and failed hydraulics. Use `[splitbrake]` for slippery shoulders on either side and `[car_hand]` for handbrake turns. The `[impactfaces]` and `[wallslide]` tests cover rotated cars, broad and narrow strikes, glancing approaches and direct stops. The `[racefield]` tests include recovery during a multi-car crash.

## Cars in the rain

The wheel solver uses the speed of the footprint over the road in both directions along the surface. A car that slides sideways at speed can still ride on a water film. Spinning a tyre at a standstill cannot create that lift. When the wheel leaves the ground, pressure drains at the same rate as at a dry exit. A quick hop therefore retains more lift than a long jump. The existing tyre wear, inflation, load and rain compound rules still apply. The `[wetcar]` tests exercise these transitions and the wet paint response.

Each car carries its own wetness. The shaders receive the eight nearest cars within 300 m. [Paint beads](../../shaders/car_rain.glsl) use part coordinates, and glass uses the original pane coordinates on both sides. The cockpit view reduces the distortion and reflection from drops close to the eye. Fine surface detail fades with pixel size. A car that drives under a roof keeps its film while it dries. Scuffed panels retain more roughness than intact paint under that film. A splash on the car throws a small spray and skips the expanding rings used on the road.

## Road car colours

The [factory palette](../../src/engine/car_colours.h) gives civilian
traffic 48 base colours. Each of the nine traffic classes uses all 21
slots for distinct shades, with the last truck slot reserved for the
recovery livery. Saloons and estates tend towards neutral colours,
while compact cars and coupes include brighter reds, blues and copper.

The body and colour both come from the same look byte. Alternate models
such as the Faro use a subset of their class's slots. The renderer
looks up the RGB value in linear space at assignment time. The existing
finish determines whether a car has a solid, metallic or satin surface.
Race graphics and service liveries keep their own colours.

For a fixed vehicle, `car_colour::Factory` stores its original key colour
separately from the visible tint. Keep the first RGB triple unchanged
when editing a colour. It contributes to the saved vehicle key and
registration plate. Only the body paint parts take the new tint.

The `[carpaint]` tests exercise all 188 civilian traffic combinations.
For a live check, `VIBE_TEST_ENTER=commuter,180,0.65,150` logs the tint
and finish before entry and at the wheel. The plane spotting area above
the airfield has a spruce Quill, cobalt Faro and copper Mesa side by side.

## Vehicle finishes

The motion blur pass treats the clear-coated body and its graphics as one surface. It samples along their own velocity and checks the full filter footprint at paint and wheel edges. This prevents the road from dragging a narrow painted stripe into its blur.

On 2026-12-20 the white Comet GT at 190 km/h showed 202 orange pixels outside its splitter in the old pass and zero in the new one. The check compares a 190 × 121 crop starting at (878, 538) against the same view with motion blur off, allowing two pixels around each orange pixel in the reference. Orange means red at least 25 in 8-bit display values, above 1.45 times green and 1.4 times blue. Motion blur took 0.10 and 0.11 ms respectively in one sample of each view at 1440 × 810 output. This is a local check for colour leakage.

The finish travels with each painted part. `cube.frag` chooses the clear coat roughness from the material and the uniform paint tint before applying scratches. Polished solid colours and metallic paint start at 0.06, neutral enamel at 0.13 and dusty work vehicles at 0.24. Matte paint keeps its separate surface.

`northbank::body_finish` selects the finish for each of the 14 Northbank cars. The white #12 is satin. The other cars have a polished coat, including the white #27. `car_paint::livery` gives the stripes, number panels and digits the body's sheen. A solid pigment with material slots `(-6,-13)` requests polished paint even for black or white. Only an albedo slot of `-13` adds metallic flakes. Fire saves each part's tint, fallback colour and both material slots once. Repair restores them separately so graphics and registration plates keep their original materials.

Metallic flake positions and tilts move with the panel. Individual glints fade as a pixel covers several flakes. On curved polished panels the deferred pass estimates the change in surface normal from adjacent paint pixels and broadens the direct sun and lamp highlights. Sharp creases and trim edges are excluded. The reflection ray still uses the original coat roughness.

The paint shader limits the peak of a direct highlight by adding 0.00036 to the squared GGX width. This keeps the peak below the old maximum while allowing a wider highlight to grow monotonically dimmer at its centre. Adding a constant to the denominator had removed energy from very narrow highlights, so small changes in the normal variation could make a highlight widen and brighten together. The `[carpaint]` tests compile the same functions from `car_paint.glsl`, check the peak and integrate the projected distribution over a hemisphere.

`shaders/car_paint.glsl` separates pigment from the clear reflection in the deferred pass. Solid paint has a weak tinted base highlight, and polished metallic paint reflects more light from the flakes. Sun, lamps and the environment use the same coat reflectance. Wear reduces the polish. A reflection ray that misses the scene samples the atmosphere and estimates cloud cover by projecting to the cloud layer and reading the cloud shadow map. This also supplies a sky gradient when traced reflections are disabled. It adds no reflection rays. Geometry hits keep the existing scene lighting and denoising.

On 2026-12-18, six matched parked views at 1920 × 1080 with a 1440 × 810 internal render averaged 1.127 ms before and 1.131 ms after for the deferred lighting pass. These are three post-startup samples per car for cars 1, 2, 4, 5, 42 and 43 on the development PC. They measure this pass in those views only.

On 2026-12-19, the deferred lighting pass at Northbank took 0.82, 0.90 and 0.84 ms before the paint changes and 0.82, 0.90 and 0.85 ms afterwards for the navy saloon, #27 and #12 respectively. These are single samples at frame 182 from matched parked views at 720 × 405 internal resolution and 1440 × 810 output. They give no estimate of timing variation during a race.

For the motion check, the navy saloon coasted east along the Northbank straight at 193–195 km/h. Each run captured frames 276–290 at 1440 × 810. In the boot lid rectangle x=917–968, y=425–442, sum the positive part of Rec. 709 luma minus 100 in 8-bit display values. This measures the bright spot across several pixels even when its centre clips. The standard deviation of this sum divided by its mean went from 7.55% to 3.86%. Mean intensity by this measure rose 11%. These numbers cover one camera angle and one highlight. Deferred lighting at frames 182 and 243 took 0.82 and 0.63 ms before, 0.82 and 0.62 ms after.

## Tyre smoke after a second skid

The outer smoke grid stays with the old cloud while a car drives away. A second skid can
start beyond that grid before the cloud dissipates. Rejecting that source based on the old
grid prevented the simulation from moving to the car. Large particle puffs filled the gap.

With the volume enabled, `wheel_uses_volume` accepts the driven car's tyre smoke and dust
even outside the current field. In `vk_engine/car_smoke.cpp`, those sources take priority
over the usual 1.5 s delay when switching vehicles. `place_cascade` keeps the part of the old
trail that fits. Other cars outside the field still use particles.

To reproduce on the runway, use `VIBE_TEST_JEEP=0,0`, `VIBE_TEST_JEEP_AT=330,-331,1.5708`,
`VIBE_TEST_KEYS=0.1:WH;2.5:WB;8.4:HD;9.5:H;10:WH;14:W` and `VIBE_LOG_SMOKE=1`.
At 11.2 s the second slide kept the same 0.95 smoke intensity. The volume received mass
2.20 instead of zero and the car's particle count (including exhaust) fell from 351 to 1
in the one-second sample. The grid coverage checks are in `tests/test_car_smoke.cpp`.

## Vehicle access through AR

Toggle the glasses with the grave accent key. The vehicle card shows a green open lock for immediate entry, an amber lock and progress bar for a hackable car, or a red lock with the reason entry is blocked. A remote driver can offer a passenger seat. The displayed action follows the player's Use binding.

- `engine/car_access.h` assigns a stable lock to civilian traffic by view slot and appearance. Seven of ten hash buckets are open, two are hackable and one stays locked (2026-12-25; before, two of five were open). Service vehicles keep their own availability rules. Static scenery has no drive model and stays locked.
- **Cars in a place's bays can be driven** (2026-12-25, the owner: "in some places i cannot find a car to drive in"). They were scenery drawn by
  `package_stream.cpp`. `pkg_parked` finds the one next to the player, `jeep.cpp` `take_parked` makes a players' car of the same kind and colour in its
  place (a client asks the host) and the bay stays empty. Somebody who joins later still sees the scenery car in that bay. `VIBE_TEST_NPC_CAR` mode 2 tries it.
- **Speedboats pass under bridges** (2026-12-25): `car_ground` answers with a bridge's deck, which the boat took for the river's bed; `speedboat.cpp`
  `under_bridge` asks again below the deck. `VIBE_TEST_BOAT_AT=<x>,<z>,<yaw>` starts the test boat elsewhere.
- **Wheelie bins are loose things** (2026-12-25): `prop_break.h` `WheelieBin`, 22 kg, stood at the houses of Shoreside and on the refuse lorry's round by
  `roadside_break.cpp` `loose_bins`; `tools/residential/make_shoreside.py` writes their places into the `.col` files (`wheelie_bins`).
- In the starting bays the red sports car is open, the black one and green pickup are hackable, and the dark blue saloon is locked. The first example of each driveable model remains available. A hacked car stays open for the local session. The saved active car opens on resume.
- `ui/ui_gamehud.cpp` passes the visible target to the next input frame. `jeep.cpp` checks the entry distance from the player's eye to the vehicle's centre line, including long trucks and buses. Keep the same car in sight and within 3.6 m while holding Use for 1.5 seconds. Release, lost sight, menus, a different vehicle or a car driving away cancel the attempt. Completing it starts the normal boarding animation.
- NPC transfers use `NpcCarTake`. Its first two payload values carry the phase (0 for direct entry, 1 for start, 2 for finish) and the look byte. For a hack, the host checks the same car, elapsed time, proximity at both messages and its own simulation before allocating a slot. The client enters that exact slot after confirmation. The local view checks line of sight.
- Run the `[ar]` tests for selection and interrupted holds. For an in-game check, `VIBE_TEST_ENTER=arhack,180,-0.75,260 VIBE_TEST_AR=hold,325,800 VIBE_LOG_ENTRY=1` walks through the normal transfer of a parked NPC car. The two frame numbers after `hold` simulate holding Use.

## The jeep (2026-11-22)

`vk_engine/jeep.cpp`, `PhysicsWorld::vehicle_*` (`physics_world.cpp`), `tools/jeep/make_jeep.py` -> `assets/jeep/` (`body.mesh`, `wheel.mesh`, `steering.mesh`, `jeep.json`: wheel places, seat, steering hub, collision boxes; `tex/paint.png`, `tex/canvas.png` in texture slots 34 / 35).

- **Physics**: Jolt's `VehicleConstraint` with a wheeled controller: 1.25 t, four sprung wheels (cast cylinders), engine with a torque curve, clutch, four gears and reverse, a differential per axle (40 / 60), anti-roll bars. An ordinary rigid body: it rolls, and stops against what it hits. Front is -z; wheels 0 / 1 front left / right, 2 / 3 rear.
- **The world for it**: Jolt has a heightfield for the home tile only. Round the jeep it gets a ground patch (128 x 128 at 2 m, from `world_ground_height` on a worker thread, renewed 48 m from its centre; a hole where the home tile's own heightfield is) and the obstacles within 70 m as boxes: `wv_cols_` (trunks), `world_.aabbs`, the guard rail (`hw_rail_boxes`). New kinds of solid things must be added in `jeep_feed_world`.
- **Drawing**: through the static-mesh path, `jeep_draw_` (the wheel four times), each part with `xf` and `xf_prev` (`CastleMeshGpu::xf_prev`: motion vectors for moving parts - keep it equal to `xf` for what stands still). `jeep_signature()` is in the ray-tracing structure's signature.
- **Driving**: Use gets in (within 3.6 m) and out. Forward / back: throttle, brake, then reverse. Steering is rate-limited and lighter at speed. Jump: handbrake. On its roof and at rest for 2.5 s it is put back on its wheels. The weapon is hidden. While driving the engine stays in home's chart (`rocket.cpp`): the vehicle's physics is in home's coordinates. Home's chart only, for now.
- **Gravity is 25 m/s2 here, not 9.81** (`physics_world.cpp`, for the feel of the player's jumps). The vehicle falls at 9.81 (`mGravityFactor`): built from real numbers - mass, springs, tyres, engine - it only behaves like a car under the Earth's gravity. At 25 it sat on its bump stops, cornered at 2.5 g and stalled on the slightest hill. The springs are sized from the weight per axle (not Jolt's frequency setting, which uses a much smaller mass). Tyres let go past about 6 degrees of slip and hold about half when sliding; the rear a little less than the front.
- **Camera**: stays behind the jeep by itself and turns with it a little late (`cam_yaw`). Holding the right mouse button the mouse looks round (`orbit_yaw / orbit_pitch`); released, the view returns. The player's own body is not drawn nor ray traced while driving (`body_rt.cpp`). It is parked on the concrete in front of the pavilion.
- **Loop order** (`vk_engine.cpp`): `jeep_tick` (controls; clears the player's inputs) -> `loop_simulate` (physics) -> `jeep_after_sim` (parts, camera).
- **Tests**: `VIBE_TEST_JEEP=<throttle>,<steer>` drives it (steer `9`: follows the course at throttle x 30 m/s), `VIBE_TEST_JEEP_AT=<x>,<z>,<yaw>` places it, `VIBE_LOG_JEEP=1` logs place, speed, gear and wheel contact once a second. Measured: 12 km course at 80-88 km/h, four wheels down throughout.

## Vehicle and ground fires

The smoke solver carries unburnt fuel in `t0.z`. Pass 3 of [smoke_fluid.comp](../../shaders/smoke_fluid.comp) uses the local fuel fraction to approximate mixing. The consumed fuel contributes black soot and transparent exhaust. The instantaneous reaction rate in `t0.w` drives buoyancy and the short-range light gathered in the existing lighting pass. The solver uses the same pressure projection, wind and solid boundaries as tyre smoke. It does not simulate oxygen or chemical species.

[car_smoke.cpp](../../src/engine/vk_engine/car_smoke.cpp) places the vents on the deformed body. The bonnet height and the cabin mask must agree in the CPU, the fluid shader and [smoke_march.frag](../../shaders/smoke_march.frag). Parked and moving traffic use the same vents as the player's car. The finest grid can follow a ground fire up to 250 m from the camera. The driven car keeps priority while it emits smoke. A small distance bias keeps the grid from jumping between neighbouring fires.

[fire_plume.h](../../src/engine/fire_plume.h) subtracts each moving vent's velocity from the wind at bonnet height. This determines the lean of the fuel source, the rising gas and the short flames. Air crossing the bonnet turns upwards along the windscreen. The fluid solver shears the injection and expansion profiles downwind, mixes in passing air and advects in world space. A burning fuel tank and an engine fire on the same vehicle share the bonnet vents. The fine grid reserves room behind the moving car. Flame particles use the RGB slot for the emitter velocity at release, so their projected axis follows the motion relative to the vent. The flame shader calculates its own colour. Wheel sources and ground fires keep their original flow.

[fire_plume.h](../../src/engine/fire_plume.h) assigns one fuel source to each ground fire that fits the shared field and the 16-source budget, then spends spare slots on hot soot. The initial surge tapers off over six seconds. Heat carries soot into the coarser grids above the fire. The volume replaces both the smoke column and the lingering particle cloud from the blast. Sparks and short flames at panel gaps remain. Fires outside the grids, over budget or with volume rendering disabled emit particle smoke after a 150 ms grace period.

Use `VIBE_TEST_PARTICLES=0,1.35,3,14` for three fires 14 m ahead of the camera. Add `VIBE_TEST_CRASHFX=2.6:npcfire` to ignite the nearest traffic vehicle after 2.6 seconds.

The volume and particle paths share [fire_radiance.glsl](../../shaders/fire_radiance.glsl). The smoke auxiliary image carries visible flame intensity in the fourth channel for reconstruction and motion. To compare the paths, run a stationary vehicle with `VIBE_TEST_CRASHFX=0.2:fire;0.4:total;0.5:age14` and compare against `VIBE_FIRE_SPRITES=1`. Check that smoke rises clear of the bonnet and that the cabin blocks the light of flames behind it. For a side view, use `VIBE_SHOT_CLOCK=1` to keep the particle clock in sync with the fixed physics step, `VIBE_TEST_JEEP=0,0`, `VIBE_TEST_JEEP_ORBIT=1.48,-0.12,5` and `VIBE_TEST_CRASHFX=0.2:fire;0.3:age14;2:push75` on an open road. Check that the flames trail back as the car picks up speed. The tests use the `smoke`, `gpup`, `fireflow` and `crashfx` tags.

## Cars: more than one, marks, smoke, the driver (2026-11-22)

Additions to "The jeep" above (`jeep.cpp`; the type is still called `JeepState`, one per car).

- **Car paint and clear coat** (2026-12-01). Painted parts use `CastleMeshGpu::tex_albedo` values of -6 for solid paint, -13 for metallic flakes, -14 for satin and -15 for dusty work vehicles. See [Road car colours](#road-car-colours) for assignment. `cube.frag` writes material 12 or 13 and packs coat roughness with the flake glint in `gbuffer1.b`. The deferred pass uses a single reflection ray. `rr_guides.comp`, `glare_find.comp` and `gpu_decal_apply.comp` also recognise these materials. Use `VIBE_TEST_PAINT_MATTE=1` or `VIBE_TEST_PAINT_GLOSS=1` to compare finishes on the same civilian colours.

- **Several cars** (`jeep_all_`), one simulated: `jeep_` is the car last got into and the only one in the physics. The others stand where they were left (`jeep_park` / their last state), drawn but not simulated and not solid. Use at another car removes the vehicle from the physics and makes it again for that car where it stands. A new car: a folder under `assets/` with `body.mesh`, `wheel.mesh`, `steering.mesh` and a json like `jeep.json`, a line in `init_jeep` with its `VehicleDesc` (mass, centre of mass, drive, gears, engine, springs, grip) and its materials in `kJMats` / `kSMats`.
- **Centre of mass** is set (`com_height`, `front_weight`; `OffsetCenterOfMassShape`), not left to the collision boxes - theirs is a solid block's, at window height: the car rolled over about the wrong point and far too easily. A box over each axle out to the tyres' outer faces is added, so on its side it lies on its wheels.
- **Tyre marks and smoke** (`jeep_marks`, `jeep_fx`): per wheel, sliding = sideways speed of the contact point, or wheel speed against ground speed (spin, locked). On a hard surface (the road, a slab) it lays a mark - points along the ground, drawn as flat strips (`fx_ribbon.frag` kind 6) - and smoke (mist billboards, kind 5); off-road only dust. 700 points per wheel are kept.
- **The driver**: the player's body is put in the seat (`jeep_driver` -> `player_body.cpp`: `body_model_` from the car's transform, hips on the seat) and posed by `CharacterAnimator::seated` - from the rest pose: thighs forward, shins down, back against the seat, wrists fitted to the rim, the hands going round with the wheel up to a quarter turn. The head is drawn (the camera is outside). `JeepState::hip`, `legs`, `rim_r` per car.
- **Tests**: `VIBE_TEST_CAR=<n>` which car is simulated first, `VIBE_TEST_JEEP_SKID=<s>` full lock and handbrake after s seconds, `VIBE_TEST_JEEP_ORBIT=<yaw>,<pitch>,<distance>` holds the view round the car.

## Round of 2026-11-22, evening: car park, bridge, lights, screens, quality levels

- **Car park** (`rocket.cpp place_parking`): an asphalt slab east of the pavilion, level with the apron it joins, bays (`parking_bays_`), a kerb, lamp posts, a ramp to the highway's edge. The level terrace round the pad was widened for it (`terrain.cpp pad` and `shaders/world_map.glsl wm_pad`: 150 m level, blended out by 270 m - keep the two in step).
- **Paved places and vehicles** (`drive_pads_`): rectangles with a height (a ramp when the two ends differ). The vehicle's ground patch is the higher of terrain and these, and round each the ground comes up to it over 1.5 m (a kerb a wheel rolls over). A floor under the wheels is never an obstacle box (`jeep_feed_world`). The apron is one of them.
- **Cars** (`init_jeep`): kinds in `assets/<kind>/` (jeep, sportscar, saloon, pickup; each from `tools/<kind>/make_*.py`), one or more colours each (`jeep_load(..., paint)`; material `-6` = glossy paint, `cube_surface_helpers.glsl`), each kind its own `VehicleDesc`. They stand in the car park's bays. `car.json` may give `hip_driver` and `legs`.
- **Car lights**: L toggles the head lights of the car driven. The beam is the hand torch's light (the scene's one cone light with its glow in the air: `jeep_headlights` -> `descriptors.cpp`), the lamps are emissive parts (`JeepState::kind`), flares in the FX pass (`jeep_fx`). Brake lights by the pedal or the handbrake.
- **The view from a car**: the middle mouse button steps near / medium / far (`cam_mode`).
- **Bridges** (`bridges.cpp`, `highway.cpp`): a stretch of the course whose natural ground is under water somewhere is a span (`g_spans`). No shelf is made there - `highway::ground` returns the natural ground, the baked field says "no road" - so the river reaches the sea, and `place_bridges` builds a box girder on piers with the road's surface, a walkway, railings and lamps. `highway::deck(x, z, h)` is its surface (the vehicle's ground patch uses it); for a walker it is boxes a metre long. Static meshes with the launch site's (the course lies in home's chart). `VIBE_NO_BRIDGES=1`: none.
- **Concrete without repetition**: the apron's texture carries only grain and joints; tone per slab, stains and cracks come from the place in the world (`cube.frag`, slot 24). Grass is cut on the whole apron square, not a circle (`home_grass_cuts_`).
- **Displays** (`cube.frag`, slot 36 `kTexScreens`, `levels/city/office/tex/screens.png`: 8 pictures, 4 x 2): `make_office.py screen()` gives every display uv = its number + 0..1; each shows one picture and changes every 16 s, not all at once (time = `scene.water_params.w`).
- **Quality levels** (`settings.cpp apply_foliage_quality` / `apply_shadow_quality`; first in the menu's Game tab; saved as `foliage_quality`, `shadow_quality`): foliage low .. insane sets densities, detail distance, plant and grass draw distances (and replants the forest); shadows low .. high sets the sun's rays per pixel, whether rays through trees test every leaf (`foliage_ray_mode`), screen-space instead of ray-traced ambient occlusion on low and medium, the terrain's shadow steps and the grass's shadow rays. Measured in the forest scene at 1440p on the AMD card: shadows 23.6 / 25.7 / 27.9 ms; foliage low .. insane only 28 .. 30 ms - fewer trees uncover more raymarched ground, which costs as much as the trees did. The terrain march is the floor there. `VIBE_TEST_FOLIAGE`, `VIBE_TEST_SHADOWS` force a level.
- **Memory**: `VIBE_LOG_MEM=1` logs video memory, RAM, allocations and streamed counts every 600 frames (`mem_log.cpp`). Measured over 34,000 frames of riding the course at 110 m/s: flat (3754 MB video, RAM steady, allocations 1601-1614). Never run two test batches on the test PC at once: the second seems to hang.
- **Memory, 2026-11-26** (RTX 4080, shaders in the cache): 1.6-2.0 GB in use at the castle and along the coast highway, flat over a 4.5-minute ride at 40 m/s (video 4225 MB, host-visible 128 MB the whole way); about 1.8 GB more for a short while as the ride passes the launch site (its parts and glass stream in, then out again). "Committed" stays ~4.5 GB above "in use": 144 regions of 33 MB that the driver commits, 3 % of them resident - about the size of the video memory the game holds, so taken to be the driver's backing for it (not RAM in use; not ours to free). The first-start shader compile was the 15 GB: see "One background build at a time" above. `VIBE_LOG_MEM` now also logs the host-visible heap, `=<frames>` sets the interval.

## Tyres and handling (2026-11-22, late)

What makes the cars drive like cars (`physics_world.cpp vehicle_create`, `jeep.cpp jeep_tick`), each found by measuring (`VIBE_TEST_JEEP_TURN=<s>`: full lock after s seconds, logs speed and sideways g):

- **The tyre's curves are the grip.** Jolt's default combines the tyre's friction with the friction of the body it stands on (made for solids touching); the home tile's heightfield has 0.2, which left under half the grip there. `SetCombineFriction` is a no-op now.
- **Curve shape**: steep rise, a peak (12 % slip along, 8 degrees across), then a gentle fall to about four fifths - a measured tyre's shape. A curve that falls to half past the peak makes the car plough straight on at full lock.
- **One grip per tyre** (`SetTireMaxImpulseCallback`): what a spinning or locked wheel spends along it has not across. Jolt limits the two separately.
- **The air** (`VehicleImpl::Aero`, a step listener): downforce and drag per car (`VehicleDesc::downforce`, `drag`), by speed squared.
- **Steering from a key** is limited to the lock the tyres can use at that speed: atan(wheelbase x grip acceleration / speed squared) + the slip angle of best grip. More scrubs the front tyres or trips a tall car over.
- **Traction control**: the throttle is eased while a driven wheel spins (not from a standstill, not with the handbrake).
- Measured after: sports car about 1.1 g at 60-75 km/h on full lock, jeep about 0.9 g, neither rolls; the course at 108 km/h on autopilot.

## The brush tyre and the stability helper (2026-12-04; the default since round 4)

Files: `engine/tyre_brush.h/.cpp` (the tyre, the grounds, the helper, the switch: no Vulkan, no Jolt, no allocation), used by `engine/cage_car.cpp` ("THE BRUSH TYRE", "THE STABILITY HELPER"); tests and the bench `tests/test_tyre_brush.cpp` (`[tyre]`, `[tyre_bench]`). From the study of the reference racing game, written from its maths with our own names and numbers.

- **Who drives on it**: only the cars a player drives (the cage-driven car). The NPC traffic, commuters, ambulances and tippers move on their own path-following code (`src/npc/`) and share no wheel force with it - nothing of theirs changed. Jolt's rigid vehicle (the fallback, `VIBE_CAR_CAGE=0`) keeps its own tyre.
- **The model**: the contact patch is 8 bristles; its length comes from how far the load presses the tyre flat, so cornering stiffness grows with the load without a table. A bristle is bent along by the slip ratio and across by the slip angle, more the further back it is; the load is spread as a flat-topped hump that moves back under drive. Each bristle is tested alone against one friction ellipse: it holds (its elastic force) or slides (the sliding friction - less than the holding one, less again the faster the patch slides - against the way the patch really slides). The sums are the force along, the force across, the aligning torque (given to the car as a turn about the ground's normal) and the share of the patch that holds. The slips follow the speeds over a rolled distance (0.10 m); hardly rolling they are the patch's own displacement - a spring that holds a car on a slope - with a damping that fades out by 3 m/s of rolling and is held under what would stop the patch in two steps. A patch that slides whole is not wound up further (a wheel that slid to a stop does not push the car on).
- **The grounds** are changes to the tyre, not one friction number (`tyre::surface_of`, `surface_from`): stiffness / holding / sliding / load power / rolling resistance - road 1 / 1 / 1 / 0 / 0, grass 0.70 / 0.90 / 0.76 / 0.04 / 0.035, sand 0.50 / 0.80 / 0.64 / 0.10 / 0.10, snow 0.60 / 0.65 / 0.48 / 0.02 / 0.045, rock 0.90 / 0.92 / 0.84 / 0 / 0.012. The holding shares are set so each ground's peak is the grip it had (measured peaks 0.77, 0.66, 0.50, 0.85 of the road's). The car still gets a grip and a drag per wheel (`vehicle_set_surface`); the row is found between the kinds by the grip, and what a flat tyre or a bent wheel takes off scales it.
- **Per car** (`Car::init`): the tyre is sized so its peak is the grip the tyre before it had (`tyre::peak_share`); what it loses sliding fast comes from the kind's `slide_drop`; `flat_slide` kinds hold on past the peak; the tyre is 1.5 times as stiff across as the bench's own numbers and the rear tyres 1.32 times the front (round 3, 2026-12-04: they were 1 and 1.1). `W.slip` (smoke, marks, squeal, the traction control in `jeep_tick`) reads "under three bristles of eight hold" as sliding, so those need no change.
- **Grip during a crash** follows distance rolled. After one relaxation length a small slip change has reached about 63% of its steady value regardless of the number of substeps. When the car leans or a hub bends, the wheel's tilt relative to the contact normal adds camber thrust through the same contact patch. The effect fades at walking speed and leaves the stored slip and measured sliding velocity alone.
- **Stability assistance** damps excess yaw when the rear axle steps out. The default cage uses a 1 m/s dead band, a linear gain of 5 and a quadratic gain of 2. It caps the request at 5 rad/s² before applying vehicle strength and up to 1.5 times the request off throttle. Assistance builds between 4 and 10 m/s and releases with the handbrake or a burnout. Each wheel contributes progressively over the first 15% of its static load. The weaker axle's lateral capacity after braking or driving limits the moment through the actual wheelbase and yaw inertia. Losing either axle removes that moment. This is a yaw damper, with no individual brake actuation. See [tyre and chassis tests](../../tests/test_tyre_brush.cpp).
- **Switches** (round 4): the brush tyre is the default. `VIBE_TYRE_OLD=1` or the settings key `car_tyre_old` (read live: the two tyres can be compared while driving): the tyre before it; `VIBE_TYRE_BRUSH=1`: the brush tyre whatever the settings say (the key before, `car_tyre_brush`, is no longer read - every copy had saved it as 0). `VIBE_CAR_STAB=0`: no helper. `VehicleDesc::tyre_model` (0 / 1) fixes it for a test.
- **Round 4 (2026-12-04): matched to the reference game's car** with the bench `tests/test_car_compare.cpp` (`[car_compare]`, hidden; the same manoeuvres in `tests/car_compare_drive.h`, driven outside this tree on a model of the reference car, whose numbers are not kept here). What it changed, each with a way back:
  - *A soft road tyre* (`cage_car::brush_tyre`): 19 of its load per radian of slip angle at real weight (19 x 9.81 / gravity here), front and rear alike, the slide's fall 0.3 of what it was and its sliding share 0.05 higher - grips best at 10 - 15 degrees, keeps it past the peak. Was 60 / 79 a radian (peak at 3 degrees). `VIBE_OLD_TYRE_FEEL=1`: as before, with the helper's numbers below.
  - *The helper* for the soft tyre: dead band 1 m/s, 5 rad/s2 per m/s, at most 5.
  - *ABS* (`Params::abs`, `abs_slip` 0.10; `VIBE_CAR_ABS=0`): each wheel's brake eased past the tyre's best slip, both tyres. With it braking in a bend no longer spins the saloon on the brush tyre (14.7 -> 1.8 degrees).
  - *The key's lock* (`cage_car::key_lock`, used by `jeep_tick` and the bench): the lock the grip can use + the tyre's best slip angle (`cage_car::brush_peak_angle`; the impulse tyre: 2 - 5 degrees as before) - about 15 degrees at 100 km/h - and opened by the body's slip angle when counter-steering. `VIBE_OLD_KEY_LOCK=1`.
  - *Traction control* (`jeep_tick`) by the driven wheels' spin past the road's speed, not `wheel_slip` (which counts a sideways slide: the old tyre reports one on the front wheels at speed, and the saloon's throttle was held at 43 % - 23 s to 160 km/h, now 12.4). `VIBE_OLD_TC=1`.
  - *A locked differential is a shaft* across each driven axle (jeep, pickup, SUV, and the bench's car): the two spins made one, momentum kept. Pulled together at 60 /s the tyres won and it gave no turning moment. `VIBE_OLD_DIFF=1`.
  - *Params::antiroll_rear / brake_rear* (0.7 / 0.6, as the cars were tuned): the rear axle's shares, for a car modelled on a real one.
  - *Measured*, the car built to the reference's measures, tyre before -> brush now (reference): step steer rise 0.05 -> 0.26 s (0.29), sine lag 0 -> 0.125 s (0.134), key left-right at 100 slide 1.0 -> 10.6 degrees and 0.09 -> 1.1 s to settle (11.7 / 0.98), steering past the circle at 0.3 g 0.05 -> 1.1 degrees (1.9), handbrake at 70 slide 2.4 -> 15.5 degrees (17.8), the key held at 90 and lifted 1.7 -> 31 degrees (32). Of 62 driving numbers the brush tyre is the nearer on 58; the saloon 44 of 57. Not matched: skid pad 1.23 g against 1.36 (the cage car reaches about 85 % of its tyres' peak), roll once begun 0.5 turns against 2.2 (a car landing on its wheels after a turn sideways loses 7 m/s in a tenth of a second; the body's ground friction 0.5 -> 0.875 gives 1 turn).
- **Measured** (`[tyre_bench]`: the cage car on a flat floor with the game's steering lock and traction control between the keys and the car; tyre before -> brush tyre). Saloon 4wd: 0-100 6.80 -> 6.84 s, top 224 -> 224 km/h, 100-0 46.9 -> 38.5 m, on the lock at 60 km/h 1.01 -> 1.02 g, left-right at 100 km/h 1.1 -> 2.5 degrees of slide and 0.10 -> 0.32 s to settle, the handbrake at 70 km/h turns it 67 -> 96 degrees, lifting off in a bend at 90 km/h 1.8 -> 0.9 degrees. Rear-driven muscle car (no right-foot rule in the bench): 0-100 7.36 -> 5.82 s, the foot down on the lock from 40 km/h 87 -> 54 degrees of slide, left-right 1.1 -> 5.1 degrees / 0.63 s. Off-roader: 0-100 9.88 -> 8.49 s, top 171 -> 184 km/h. Held on a slope with the brakes (15 and 25 degrees, along and across): neither moves a millimetre or shakes. Cost: one tyre step 80 - 110 ns; a car's physics step of 1/120 s 65 - 70 microseconds with either tyre (the difference is inside the noise).
- **Why it is off**: in the game (`VIBE_TEST_JEEP_PERF=1` at `road,5000`, the saloon, one run each) 0-100 was 5.93 s before and 5.97 s on the brush tyre, but thrown left and right on the lock from 60 km/h both left the road, and the brush-tyre car was tipped to 77 degrees where the other was tipped to 34. On the flat floor the same manoeuvre rolls both 2.4 degrees, so it is what happens at the road's edge and on the verge - not looked into yet. With the looser left-right at 100 km/h that is not "as easy to hold as today": the switch stays off until it is.
- **Left for later**: the engine's curve from five numbers, damage as a factor per part, the differential's lock types, tyre heat, two-slope dampers; the carcass' bend and twist; the traction control and the steering lock going by the share of the patch that holds (`Car::tyre_hold`).

## Cars: drawn between physics steps, and on the network (2026-11-23, night)

**A car is drawn between the last two physics steps** (`jeep.cpp jeep_after_sim`, `PhysicsWorld::vehicle_state_prev`). The physics runs in steps of 1/120 s and a frame holds one, two or none of them; drawn where the last step left it, the car moved by a different amount every frame. Measured on the course at 108 km/h (`VIBE_LOG_JEEP=1`, line "uneven by"): a frame's step differed from speed x time by 17 - 20 cm before, under 1 mm after. `VIBE_TEST_JEEP_RAW=1` brings the old drawing back. The camera first moves along with the car and then closes what is left (`cam_pos += velocity * dt`): following alone it hung back by speed x a time that depends on the frame's length. `JeepState::st` is this drawn state (a step behind at most); the physics' own is `vehicle_state`.

**Cars on the network** (`net_state.h` "Cars", `net.cpp` `kMsgCar`, `jeep.cpp jeep_net_send / jeep_net_receive`, protocol version 3). Rules:
- *One machine simulates a car*: its driver's, and still that machine after the driver got out, until somebody else gets in (`JeepState::net_mine`). It sends the car's state 30 times a second while it moves and once a second while it stands (so a player who joins later sees it where it is). Everybody else draws it from those states (`net_owner`) and does not simulate it; getting into it makes it yours. Two machines with the same car: whoever sits in it has it; both sitting: the lower id.
- *What is sent* (47 bytes): place, turn (quaternion), velocity, turn rate, steering angle, each wheel's height and speed, lights / brake / who drives / wheel contact. The wheels' turn is carried on by the receiver from their speed (a wheel goes round several times between two states).
- *Drawn a moment in the past*, between two states: the place along the curve through both velocities (`mix_car`: straight pieces between states 33 ms apart show in a bend), the turn the short way.
- *Times have their fraction of a millisecond* (`CarBuffer`, `MsgCar::t_frac`). At 100 km/h a whole millisecond is 3 cm: stamped and sampled in whole milliseconds the car moved unevenly by that much every frame.
- *A state is stamped with the time it is OF, not the time it is sent.* `jeep_net_send` runs after the simulation (`vk_engine.cpp`, behind `jeep_after_sim`) and gives `queue_car` the frame's clock; the session's update runs earlier in the frame, before the physics, and sent from there a state was last frame's with this frame's time. The network's clock is the frame's (`frame_clock_s_`, read where the frame's dt is measured), not the time a line of code happens to run at.
- *After a long frame the simulation is behind the clock* (the 1/15 s limit, the limit on physics steps): `sim_debt_s_`. The cars' stamps are behind the clock by it, so they stay the times of what was simulated; it drains at 1 % of the time passing, and more than 0.4 s is told as a jump (`kCarTeleport`).
- *The shared clock* (`ClockOffset`): a client's estimate of the host's clock takes the least-delayed of the last 3 s of samples and moves toward it at half a millisecond a second. (It was a running average of every sample: packets are noticed up to a frame late, and the clock followed that noise.) The delay a car is shown with follows the link at 1 % of the time passing (`CarBuffer::advance_delay`): a late packet makes it run 1 % slow, not jump.
- *The driver*: a remote player whose car says "driven" is posed in its seat (`mp_pose_avatars`, `jeep_seat_of`), as the local driver is; the position that player sends while driving is their camera and is not used.
- Not done: a car another machine simulates is not solid for the local player or car (as a parked car is not); a car's owner leaving the game leaves it where it stood on each machine, and a later joiner sees it in its bay until somebody uses it.

Measured with two instances on this PC (one drives the course on autopilot at 108 km/h, the other watches; `VIBE_LOG_JEEP=1` on the watcher, line "remote car"): the change of a frame's step from one frame to the next is 0 - 1 mm. Before the last three rules it was 6 - 13 cm.

Tests: `tests/anim/test_net.cpp` `[car]` (wire form, even motion round a bend at 144 frames a second, loss, stall, jump, parked car, the clock). Hooks: `VIBE_TEST_REALTIME=1` (a `--frames` run on the real clock instead of a fixed 1/60 s: needed for anything about evenness or the network), `VIBE_NET=1 VIBE_NET_PORT=<n>` (two test instances that do not meet a game being played), `VIBE_TEST_CAR_ECHO=1` (sender: what a receiver rebuilds against what is drawn - wheel places, axles), `VIBE_LOG_NET_CAR=1` (receiver: states that are not where the last one and the velocities say; `2`: every state), `VIBE_LOG_JEEP_NET=1` (frames whose step changed by over a centimetre; `2`: every frame's shown state).

## Cars: the guard rail, and grass under a car (2026-11-23, late)

- **A car slides along a rail or a wall instead of hanging on it** (`physics_world.cpp`, `highway_furniture.cpp hw_rail_boxes`). Measured: steered gently into the rail at 40 km/h on full throttle it dropped to 5 km/h and crawled along at 10 - 20; now 40 -> 35 -> 41 and on. Four causes, all removed: the wheels' sweep took the rail's side for ground (`VehicleImpl::WheelGround`: the wheels ignore the obstacle body - and the car's own, which the tester's default filter did and a filter of our own replaces); friction 0.5 on the obstacles (now 0.03); corners catching on the joints between a rail's boxes (`mEnhancedInternalEdgeRemoval`); a 12 cm sheet for a rail (now 40 cm, grown away from the road, the boxes overlapping).
- **Grass lies down under a car and comes up behind it** (`grass_raymarch.frag car_press`, scene block `car_press[4]`, `jeep.cpp jeep_grass_press`): the two cars nearest the camera; a blade under one is a tenth of its height, and behind the car it rises again over the stretch driven in the last 1.5 s (25 m at most), swaying as it comes up. The stretch is straight behind where the car faces now. Seen in a test drive: no blades through the car. The blades rising behind it, looked at on 2026-11-24 (straight across the meadow by the highway at 28 km/h, from above and behind: `VIBE_TEST_JEEP=0.3,0 VIBE_TEST_JEEP_AT=1697,930,3.14159 VIBE_TEST_JEEP_ORBIT=0.5,-0.55,10`): a flattened lane the car's width behind it, closing to nothing over about ten metres. One still picture - the sway as they come up was not watched.
- Checked: a jeep placed by the test hook at `20,120` (inside the castle's colliders) is thrown about - by the build of release 0.2.0 too - and with this build ended under the ground. Placed on open ground inside the home tile (`300,300`, `-200,400`) it stands and drives. A bad place for the test, not a fault of the home tile.

## Tyres and race audio

The driven car has two [tyre voices](../../src/engine/tyre_voice.h). Each axle follows its hardest sliding tyre on pavement. The front has a higher resonance than the rear. A broad scrub begins before skid marks appear. A locked wheel adds a low vibration and wheelspin raises the tone. Wet pavement favours hiss. The road stream handles loose surfaces and suspension bumps. Set `VIBE_NO_TYRE_SQUEAL=1` to silence both tyre voices while keeping the road and wind.

The damage system supplies impact direction, closing speed and sliding speed to the sound mixer. It also reports hard landings. Using the same events for damage and sound keeps a fast scrape from playing an extra crash because the car slowed along the wall.

Local race opponents supply their own crank speed, throttle, gear and clutch. In a pack, each rival within 7 m counts as one nearby car. Its contribution to the count fades to zero by 32 m. A single rival keeps full volume. With five close rivals each engine and its rolling sound play about 4.8 dB lower. This adjustment applies while driving. The player's own sound level stays the same.

Run `--tests=carsnd` to check the engine range, shift response, tyre resonances, wet grip sounds, release to silence and pack levels. For a live recording use `VIBE_TEST_RACE=northbank-comet`, `VIBE_TEST_REALTIME=1`, `VIBE_AUDIO_RECORD=build/trshot/comet.wav` and `VIBE_LOG_OWN_ENGINE=1`. The logged sample counts mark each shift in the recording.

## Live powertrain audio (2026-12-16)

- The sound sets map to `car_powertrain_sound.h`. In live builds the ten compression-ignition profiles bypass script loading. They schedule pilot and main injection per cylinder and release pressure into a resonant exhaust. Displacement, compression, firing order and resonance are design values. The police car shares the saloon script. Older diesel scripts and baked loops remain for offline use and distance fallback.
- The physics snapshot carries clutch engagement and signed crank load. The cage reports axle torque before the differential split, divided by gearing and peak engine torque. The rigid fallback estimates it from the engine curve and damping. An open clutch lets indicated RPM coast against flywheel inertia through shifts. Above idle, sustained negative load on a closed pedal cuts fuel after 120 ms. A blip, a clutch release or a return toward idle restores firing. See `VIBE_LOG_OWN_ENGINE` for the two inputs.
- `car_voice.h` tracks turbo speed, plenum pressure and bypass opening. The player's boost button can engage the compressor on any car. Wheel spin and final drive supply shaft frequencies. Gear changes excite the clutch and load reversals excite the casing. These effects do not change torque.
- The exhaust stream paces the engine thread. Intake and engine bay use independent readers so Doppler differences or a muted secondary source cannot stall the simulation. The three sources use body coordinates from the wheel centres. Ridden streams keep their close gain with reduced positional panning.
- Engine health controls intermittent misses, knock and shutdown at the driving model's 8% threshold. Lower rear cage displacement estimates exhaust damage. The old loop fallback does not reproduce individual cylinder effects. Run `--tests=carsnd` to check the profiles and signals.

## Cars: the dial, turbo, a passenger, street lamps (2026-11-23, night 2)

- **Speedometer** (`jeep.cpp jeep_hud`): a dial bottom right (since 2026-12-07: the weapon panel it stood over is gone; white and grey, the needle and the revs' limit red) - needle and figures for the speed, the gear, the revs as an inner arc, the turbo's tank as the outer arc.
- **Turbo** (Sprint while on the throttle; `JeepState::turbo`): 3.2 s of extra push (7.5 m/s2 along the car, with two wheels down), a blue glow at the tail. It fills again in 9 s once it has been off for 0.8 s; run dry it must reach a quarter before it works again. `VIBE_TEST_JEEP_TURBO=1` holds it (measured: 30 -> 67 km/h after the same six seconds from rest).
- **The view** is nearer: 2.7 / 3.3 / 4.0 m behind (was 4.3 / 6.4 / 10.5).
- **Steering from a key** asks for four fifths of the tyres' grip, the full grip only after the key has been held for over half a second; the wheel turns more slowly the faster the car goes and returns twice as fast as it goes out. **Tyre marks and smoke** go by the tyre's slip angle (from 11 degrees), not by sideways speed alone: at speed every turn of the wheel drew them. The tyre curves themselves are unchanged. Not judged by a driver yet.
- **A passenger** (`jeep_ride_`, `jeep_ride_place`, `jeep_passenger_seat`): Use at a car another player is driving gets in beside them (Use again: out). The passenger is carried at the seat, looks round and may shoot. Others see them seated: the two low bits of the state's weapon byte are what is held, the bits above the car ridden in + 1 (protocol version 4). `VIBE_TEST_RIDE=1` gets in beside the first remote driver (seen working in a two-instance run).
- **Street lamps** (`highway_furniture.cpp`, `g_lamp`): on the landward side of the road every 40 m, for 2 km of road either way from the launch site. Their lights are not in `lamp_lights_` (they would be cut off when a site is left): `hw_lamps_near` adds the near ones when the scene's eight lamp lights are chosen (`descriptors.cpp`), at three times a lantern's strength. Seen at night: posts and lit heads; how much they light the road was not tuned.
- **Lights seen from far (2026-11-25, "distance of lights in the dark is too close").** Two limits, both raised. (a) *A lamp seen as lit*: a lamp's head is an emissive panel a hand wide facing the ground - under a pixel from a few dozen metres, so a road at night showed the nearest lamp or two. `fx.cpp render_fx` now draws a glow for every lantern (`lamp_lights_`) and street lamp (`hw_lamps_near`) between 20 m and 1600 m at night: a soft disc and a core in the `flash` ribbon, depth-tested, never smaller than 2.6 pixels (fades in 20 - 60 m, out 1280 - 1600 m; the posts themselves are streamed to 1500 m). The launch site's pad lights already had flares to 9 km, a car's lamps to 900 m: unchanged. (b) *Lamps that light the ground*: the scene block's `lamp_lights` went from 8 to 24 slots, chosen from 800 m (was 220 m), nearest first, a lamp more than 60 m off and behind the camera counted as twice as far (`descriptors.cpp update_scene_ubo`); `lamp_info.y` is the number of slots in use and every shader's lamp loop runs to it (0 by day). A light with a slot of its own (rooms by day, the control house, the rocket's flame, the chapel's candles) no longer puts out the lantern that had the slot - that one moves to a free slot from 8 up. A lamp's reach on the ground (34 m, `kLampR`) and the plant shadow maps (fixed slots, eight lanterns or fewer, 70 m) are as they were. Measured at night (23.5 h, RTX 4080, three views, 8 from 220 m against 24 from 800 m in the same build - `VIBE_LAMPS_OLD=1`): down the coast road the furthest lit lamp went from 160 m to 471 - 637 m; `w_terrain_raymarch` 2.17 / 2.19 ms and 2.35 / 2.34 ms, `deferred_lighting` 0.10 / 0.10 and 0.08 / 0.085 ms; in the station's car park 2.45 / 2.44 and 0.19 - 0.23 / 0.19 - 0.24 ms; `fx` under 0.1 ms - no cost that can be told from the noise (a pixel still only traces to the lamps within 34 m of it). Hooks: `VIBE_LOG_LAMPS=1` (lights lit and the furthest, glows drawn, every tenth street lamp's place and the road's direction there), `VIBE_LAMPS_OLD=1`.
- Not done from the same list: per-cluster culling and ray-tracing structures for the cluster LOD, the terrain's temporal upscaler, bullets against the streamed trees (`props.cpp` already hands `wv_cols_` to the physics' near set - whether a bolt stops at a trunk was not tested).

**Bolts against what the physics does not hold** (`combat.cpp update_projectiles`, 2026-11-23): a bolt's way since the last step is tested against the trunks of the trees beyond the home tile (`wv_cols_`), the road's guard rail (`hw_rail_boxes`) and the street lamps' poles (`hw_pole_boxes`). `VIBE_LOG_BOLT=1` says what stopped a bolt. Seen: bolts fired at the rail stop on it (they flew through before). The trunks: fired into the wood beside the highway from (1687, 940) in two directions (2026-11-24, `VIBE_TEST_FIRE=1`) - every bolt, 37 and 36 of them, "stopped by a tree beyond the home tile", 55 and 113 m off. (That the collider stands exactly where the drawn trunk does was not checked: the hit lay behind a bush.)

**The sun's glow stays out of the haze on things** (`ground_haze.glsl ground_haze_air`, `compose.frag`, 2026-11-23): the haze colour is the sky's no nearer than 40 degrees round from the sun. Taken straight toward a low sun it washed a mountain orange that had the sun BEHIND it (the air on this side of it lies in its shadow). Looked at on 2026-11-24 at 18:54 (close view at home, toward the sunset glow and to both sides): the far trees and what shows of the mountains keep their own colour, no orange wash. The car's view: 3.6 / 4.6 / 5.8 m behind (2.7 / 3.3 / 4.0 was too near). The street lamps at three times a lantern's strength light the road visibly (seen at night).

## Cars are solid for a walker (2026-11-24)

`jeep.cpp jeep_player_colliders()`, called at the end of the per-tick collision list (`props.cpp`). The player collides with axis-aligned boxes; a car stands at any angle. So each of a car's collision boxes is cut along its length into pieces about as long as it is wide and each piece's own axis-aligned bound goes into the list: a stair-stepped outline at most a hand wider than the car. Not the car the player sits in (driving, or riding beside another driver). Until now a car was nothing to a walker.

Checked: `VIBE_TEST_WALK=1` (new: the forward key held, the player's place logged once a second) from 12 m in front of the parked jeep at (1638.5, 727.6): the player stops at z = 729.65 and stays there - 2.05 m from the car's centre. Getting in reaches 3.6 m from the centre, so it still works from where the player is stopped. Not tried: a moving car hitting a walker (the walker is an obstacle to nothing: the car's physics does not know of the player), standing on a car, getting out against a wall.

## Car sound (2026-11-25)

**Where the sound comes from.** `engine-sim` (github.com/ange-yaghi/engine-sim, MIT) simulates a piston engine and synthesises its exhaust note. Running it live costs a good part of a core an engine, so it is used OFFLINE: each car's engine is rendered to loops, and the game plays those.

- **The tool** (outside the repo: `C:\Users\gillis\dev\engine-sim\vibe`): `CMakeLists.txt` builds the simulation core, the script interpreter (piranha) and `bake.cpp` - none of the author's graphics engine. Needs flex / bison (`C:\Users\gillis\dev\tools\winflexbison`); Boost is patched out (std::filesystem). Build: `cmd /c C:\Users\gillis\dev\engine-sim\vibe\build.bat`.
- **Bake** (run in `vbuild`, so that `../es/` is the scripts' library): `vibe_enginebake.exe ../assets/vibe_<car>.mr ../vout <car> <rpm lo> <rpm hi> <steps> 2.0`. The engine is held at each speed by the dynamometer and recorded under load (throttle 0.85) and coasting (0); each recording is cross-faded into a 2 s loop. The synthesiser's leveller is set to 13000 (at the application's 30000 every transient clipped). Then copy `vout/*` to `assets/sounds/engines/`.
- **Which engine**: jeep - Subaru EJ25 flat four (800 - 6200 rpm, 8 steps); sports car - Ferrari F136 flat-plane V8 (1000 - 8600, 9); saloon - Toyota 2JZ straight six (800 - 6600, 8); pickup - GM LS V8 (700 - 6400, 8). (`chev_truck_454.mr` does not compile with this build.) 70 files, 11 MB.

**In the game.**
- `AudioEngine::engine_*` (`engine/audio.h`, `audio.cpp`): a voice plays the two loops either side of the engine's speed, each pitched to it, cross-faded (equal power) by speed and by load, through its own low-pass; panned, with Doppler from the car's and the listener's velocity.
- `car_audio_tick` (`vk_engine/jeep.cpp`, called beside `set_listener`): the nearest 6 running cars within 280 m have a voice - the car the player drives, the NPC engine's traffic, cars other players drive. The driven car's engine speed and load are the physics' and the throttle; any other car's come from its road speed through its own gears (it changes up early when cruising, late under load) and from how it gains speed. A car that stands (parked, at a pump) is silent.
- **Far away**: volume / (1 + (d / 20 m)^1.7), and the low-pass falls from 18 kHz at 12 m to 600 Hz at 320 m.
- **In the cabin** (driving, the nearest of the three views): the own engine through 2.4 kHz; everything outside through at most 1.4 kHz and at 45 %.
- Hooks: `VIBE_LOG_CAR_SOUND=1` (each voice every 90 frames: distance, gear, rpm, load, volume, low-pass), `VIBE_CAR_SOUND_GAIN=<x>`, `VIBE_NO_CAR_SOUND=1`.

**Checked by the log, not by ear**: traffic passing a standing player (a pickup from 266 m to 24 m: volume 0.002 -> 0.125, low-pass 800 Hz -> 17.7 kHz) and the self-driving jeep (rpm following the physics through its gear changes). Nobody listened: the levels, the gear rule and the filters are first values.

**Not done**: no idle for a standing car with its engine on; no tyre, wind or brake noise; no engine start or stop; the cabin filter is tied to the nearest view (there is no real interior view); a live simulation for the player's own car (more alive than loops) was not tried.

### Grass mask: the slope is never the saved one (2026-11-25)

`levels/city/world/grass_mask.bin` holds the painted grass mask (R presence, G slope). `init_grass_mask_texture` takes only R from it: G is always baked from the land as it is now. The file's slope was that of the day it was saved; after the land changed (river valley, road shelves) it left a round bare patch in a meadow and grass on a 50 degree bank. Hooks: `VIBE_DUMP_GRASS=<x>,<z>` (the mask's slope channel round a place), `VIBE_DUMP_DELTA=<x>,<z>` (heights round a place, decimetres, 1 m apart). Cliff rock (`rm_cliff`) now starts at 1 - normal.y = 0.56 (was 0.40): only on faces that are really walls.

## Cars, 2026-11-27: burnout, speed in the view, the seat view, the chase view in a roll, handling, NPC cars on the ground, snow, head lights by day

- **Burnout** (`jeep.cpp jeep_tick` "A BURNOUT", `PhysicsWorld::vehicle_burnout`): handbrake (space) and throttle together from under 3 m/s. The brake then holds the FRONT wheels only (the rear wheels' brake torque is taken away for as long as it lasts), the handbrake is not used, traction control is off, and the rear tyres hold 0.55 of their grip along (the tyre impulse callback) - the rear wheels spin up, the engine goes to its limit, the car stays put. Smoke from the rear wheels is three times as thick, lives 1.7 times as long, bigger puffs (`jeep_marks`, up to 480 puffs). Let go of space with the throttle down: it launches. At speed space is the handbrake as before.
- **Tyre squeal** originally used a single six-second recording for the entire car. See [tyres and race audio](#tyres-and-race-audio) for the current model.
- **Speed in the view** (`jeep_fov_extra`, added in `world_render.cpp` where the FOV is set, capped at 115): +5 degrees from 54 to 198 km/h, +6 more while the boost pushes; eased in over ~0.3 s, out over ~0.7 s. While boosting the view shakes by about a centimetre (the camera only, not the car). 40 % of it in the seat view. `VIBE_CAR_FOV_SPEED=<deg>`, `VIBE_CAR_FOV_BOOST=<deg>`.
- **The seat view** (fourth step of the middle mouse button, `cam_mode` 3; `VIBE_TEST_JEEP_VIEW=3`): the eye at the driver's hips + (0, 0.70, -0.10) in the car's frame (`VIBE_COCKPIT_EYE=x,y,z`), looking along the car with its pitch (not its roll: the horizon stays level). The right mouse button turns the head (110 degrees each way, 60 up, 45 down); let go and it comes back in ~0.2 s. The cabin sound (engine through the cabin's low-pass, the rest muffled) and "no rain on the lens" now go with this view; before there was one they went with the near chase view.
- **The chase view in a roll** (`jeep_after_sim`): `cam_tumble` (0 on the wheels .. 1 rolling or flying: up vector under 0.55-0.85, no wheel down and moving vertically, or turning about a level axis faster than 1.2-3 rad/s; up in 0.1 s, down over 0.6 s). With it the view's heading comes from the way the car moves instead of its nose (which points anywhere in a roll), it swings round after it at 1.2 instead of 4.5 /s, closes on its place at 3.5 instead of 14 /s, and stands 0.9 m further back. The pivot is the car's centre of mass (the body's origin is on its ground line and swung a metre round the centre in a roll). The view goes up over any ground between it and the car (four points along the line), and never under the ground.
- **Handling** ("sluggish, as if gravity is too low"; `init_jeep` "HANDLING, 2026-11-27", `VehicleDesc::gravity`). Every kind: the car falls at 14.2 m/s2 (was 9.81; the springs and the tyres are sized from it, so the sag and the grip in m/s2 are what they were - it lands sooner and floats less over a crest, it does not corner harder by it); springs 12 % stiffer and damping +0.06; grip x1.06; engine inertia x0.8; steering rate 3.4 rad/s at rest (was 2.6). `VIBE_CAR_TUNE=old`: all as before. `VIBE_TEST_JEEP_PERF=1` (with `VIBE_TEST_JEEP=0,0` and `VIBE_TEST_JEEP_AT`): 0-100 km/h from rest, 4 s at 60 km/h, full lock with the throttle at 0.45 for 4.8 s (the sideways acceleration from the change of velocity across the car, its peak and its mean over the last 2.8 s; the body's roll), then the brakes. `=2`: on open ground (the launch apron from 1610, 765 heading west): only up to 60 km/h, then a steady full lock to the right. Measured, sports car, old / new: 0-100 on the apron 4.48 / 4.40 s (on the road 4.27 / 4.38 s); steady full lock from 60 km/h with the throttle at 0.45: 1.31 / 1.40 g on average over 2.8 s, body roll up to 2.5 / 3.2 degrees, all four wheels down, both 76 km/h at the end. (Measurements that ran into a guard rail or the terrace's edge were thrown away.) The fall itself (landing, crests) was not measured.
- **NPC cars on their four wheels** (`npc_cars_place`, `car_ground`, `car_on_ground`). The NPC engine's height for a car is its lane's: the course's centre line (points 20 m apart, eased toward a point ahead), with nothing of a bridge's deck, a paved place, the crown where a car overtakes on the other side, a region's ground - and not moved at all while a car is struck and slides, or stands with its driver shot (its `step_car` returns before the height is set). So within 320 m of the eye the body is laid on the ground under its four wheels: `car_ground(x, z)` is the ground the simulated car stands on (inside the home tile its heightfield, else the world's formula with the road's shelf and crown; drive pads with their kerb; a bridge's deck), `car_on_ground` the plane through the four wheels - height, pitch, roll. The lean and dip from how it moves are laid on top as before. Beyond 320 m: as before. `VIBE_NPC_CAR_LANE_Y=1`: as before everywhere; `VIBE_LOG_NPC_GROUND=1`: cost and one car's lane height against its wheels' ground every 300 frames. Measured (`VIBE_LOG_NPC_GROUND`, coast road by the station): 7.9 us a car, 0.055 ms a frame with the cars in reach; on the straight the lane's height and the wheels' ground agree to 1 cm, on the climb north of the station (1649, 451) the lane's was 23 cm under the road.
- **A car that is put somewhere stands on its wheels too** (`car_settle`): the cars in the car park at the start, an NPC car that becomes a players' car (was put flat at the NPC engine's height - the car a player takes after shooting its driver hung in the air or sat in the ground until it was simulated), and a players' car that is struck and slides (`cars_collide`: it kept the tilt and height of where it was struck).
- **Killed at the wheel** (`multiplayer.cpp`): the player gets out first (`jeep_use`), then respawns. The car stayed "driven" and the view kept following it.
- **Snow on the cars** (`JeepState::snow`, `cars_snow_tick`, `npc_cars_place`; scene block `car_snow[16]`, `scene_ubo.glsl car_snow_at` inside `snow_cover`): a car's share of the winter's snow goes down by speed x time - gone after 60 s at 72 km/h, no faster than 15 s - and comes back on one that stands in falling snow over ~3 minutes (by how hard it snows). The eight cars nearest the eye within 300 m that carry less than all of it are in the scene block (middle, heading, half width / length, floor height, share); the shader scales the snow by that share inside the car's box, with the patch pattern in the car's own frame (the patches it loses stay on the car). An NPC car lent to an agent that is driving starts without snow.
- **Head lights by day** (`jeep_headlights`, `daylight_lux`): the beam's strength (52, right at night) times min(1, 5 lux / the day's light on the ground), from the sun's height and the cloud's share of the direct light (clear noon ~100,000 lux, sunset ~400, end of civil twilight ~3). At noon the beam is not given to the shader at all; at sunset it is a hundredth. **The beam's shape** (`scene_ubo.glsl car_beam_pattern`, chosen by `flash_col.w > 1.5`): a dipped beam - a cut-off 1 degree above the axis (the axis 1.7 degrees down: just under level; above it 1.2 %), 35 degrees to each side, 17 down, the brightest part just under the cut - instead of the torch's round cone. The lamps' glow (`jeep_fx`) is a third by day. Lights put on by the dusk go off again by themselves at dawn. `VIBE_CAR_BEAM_DAY=1`: the beam as before (round, full strength by day).
- **The seat view, second pass** (owner: "in-car view is not rotating when the car crashes; the arms block the view when turning; the windows distort the view from the inside"). (1) The view is fixed to the body - pitch, roll, upside down (`jeep_after_sim`, `JeepState::cockpit_q`: the body's turn followed within ~50 ms, the head's turn on top in the car's frame); the roll about the line of sight goes to `world_render.cpp compute_frame_view` (`jeep_view_roll`), yaw and pitch to the player as before. The chase view's "keep the horizon" rule was never applied here; the seat view itself had kept it ("not its roll"). `VIBE_COCKPIT_LEVEL=1`: as before. (2) The hands went round with the rim the whole 86 degrees of a full lock - one hand at the wheel's top, its arm across the eye's line (`jeep_seat`): they now follow 34 degrees, then the rim slides through them (from outside too). The driver's head is not drawn in the seat view (`player_body.cpp`, `jeep_cockpit`). (3) A car's glass with the eye within 1 m of its box (`fx.cpp`, `grass_params.y`; `glass.frag` "IN A CAR"): a twentieth of a window's sideways shift (`glass_common.glsl glass_through_k`), a faint tint, mirror 1.5 % head-on rising only at a grazing angle; never the indoor "room" mirror (a car's glass never takes `glass_->indoor`). Car glass never had the crack effect (the breakable panes are the level's parts only). Seen: thrown over (`VIBE_TEST_JEEP_FLIP=1.0`, jeep): the world upside down, the dash fixed at the bottom of the frame; full lock both ways standing (`VIBE_TEST_JEEP=0,1` / `0,-1`): one forearm low in a lower corner, the windscreen clear; the jeep's windscreen in the sun at 15.5 h: clear. Not checked: a closed car's side windows from inside, the 50 ms smoothing in motion, the head turn while rolled, the hands at full lock seen from outside.
- Not checked: Hooks: `VIBE_TEST_BURNOUT=<s0>,<s1>`, `VIBE_TEST_JEEP_PERF=1|2`, `VIBE_TEST_JEEP_FLIP=<s>` with `VIBE_LOG_JEEP_CAM=1`, `VIBE_CAR_CAM_OLD=1`, `VIBE_TEST_JEEP_LIGHTS=1`, `VIBE_TEST_CAR_SNOW=<share>`, `VIBE_TEST_JEEP_VIEW=3`, `VIBE_CAR_TUNE=old`, `VIBE_CAR_BEAM_DAY=1`, `VIBE_NPC_CAR_LANE_Y=1`, `VIBE_LOG_NPC_GROUND=1`, `VIBE_NO_TYRE_SQUEAL=1`, `VIBE_CAR_FOV_SPEED`, `VIBE_CAR_FOV_BOOST`, `VIBE_COCKPIT_EYE`.
Seen / measured: a burnout (sports car): 9000 rpm, rear wheels 73 rad/s, front ones still, the car stays put, smoke at the rear (first try: the engine stayed at idle - Jolt couples the engine to every wheel of every differential, see `vehicle_burnout`). The seat view (saloon on the course): wheel, dials, the road, no head in the way. The beam at 15.5 h: nothing on the ground; at 23.2 h: a wide wedge cut off under the trees ahead. Winter, the driven car at 0.35 of its snow beside a parked one with all of it. The car thrown over at 42 km/h (`VIBE_TEST_JEEP_FLIP`): the most the chase view turned in one frame 0.40 degrees and jumped 8.8 cm before, 0.15 degrees and 1.4 cm after (5 cm in the frame of the blow); the view keeps the horizon.
Not checked: the launch after a burnout (the test's picture is taken while it is held); the squeal and the revs by ear; the boost's view widening and shake in motion; the seat view's head turn; dusk (the beam coming up); NPC cars on a bridge, at the junction, on a region tile (the rule is the simulated car's ground, the log looked at the coast road only); a car that slides after being struck; a car driven out of snow for a minute; multiplayer (dying at the wheel, the snow and the beam on another machine).

## Six more kinds of car (2026-11-27)

Hatchback, estate, SUV, delivery van, vintage roadster, light military truck - invented designs, made the way the sports car, saloon and pickup were (`tools/<kind>/make_<kind>.py`, Blender in background mode -> `assets/<kind>/` `body.mesh`, `wheel.mesh`, `steering.mesh`, `car.json`, `preview_*.png`; the `s_*` materials, plus `j_seat` canvas for the roadster's folded top and the truck's tilt). Each has a cabin for the seat view (dash, dials, seats, wheel, mirrors), glass in every opening, head / tail / brake lamps and indicators, and front doors drawn on the box the loader cuts them from (see "Nobody walks through anything; car doors").

| kind | length x width x height, m | wheelbase / track / wheel r | mass | drive | engine (recording) | limit |
|---|---|---|---|---|---|---|
| hatchback | 4.05 x 1.78 x 1.46 | 2.55 / 1.54 / 0.31 | 1250 | front | inline five | 6600 |
| estate | 4.85 x 1.84 x 1.46 | 2.85 / 1.58 / 0.33 | 1700 | 40 / 60 | straight six | 6000 |
| suv | 4.76 x 1.95 x 1.78 | 2.85 / 1.66 / 0.37 | 2200 | 45 / 55 | 60-degree V6 | 5400 |
| van | 5.32 x 2.00 x 2.30 | 3.30 / 1.70 / 0.34 | 2400 | rear | odd-fire V6 | 4800 |
| roadster | 4.21 x 1.62 x 1.22 (open) | 2.40 / 1.30 / 0.32 | 1050 | rear, 4 gears | straight six | 6800 |
| truck | 6.26 x 2.36 x 2.95 | 3.60 / 1.90 / 0.54 | 5200 | 50 / 50, 5 low gears | big-block V8 | 4400 |

- **Where**: `init_jeep` (jeep.cpp, "SIX MORE KINDS") - each its `VehicleDesc` and one paint; they are players' cars 8..13 and stand in the car park's bays with the others. **Protocol 13** (`net_state.h`): the list of players' cars at the start changed, and so did the meaning of an NPC car's look.
- **Traffic classes**. [Car kinds](../../src/npc/car_kinds.h) lists the model folder, traffic share, speed and acceleration limits, dimensions and service station eligibility. The look byte encodes the vehicle class plus `kCarKinds` times the paint slot. `car_kind` and `car_paint_slot` recover both values. `car_show_kind` selects alternate bodies and `dir_kind` identifies the models drawn by the renderer.
- **Sound**: baked with engine-sim like the others (`dev/engine-sim/assets/vibe_<kind>.mr`; the straight six of the roadster and the V8 of the truck needed a vehicle and gearbox of their own in the .mr; the script `dev/engine-sim/vibe/bake6.sh`, out to `vout3/`), 8 steps each, in `assets/sounds/engines/` (17 MB for the six).
- **Also changed**: a police car with its siren on does not go down the middle past somebody who has not made way unless a car coming the other way still fits on its shoulder (`can_pass`) - with the new mix the half-hour traffic test found a police car and an oncoming van standing 2.2 m apart.
- Tests: `tests/test_npc.cpp` "many kinds of car, and the van and the truck are slow whoever drives them". Hook: `VIBE_TEST_CAR_ROW=<x>,<z>,<yaw>[,<step>[,<first>]]` stands the players' cars from number `first` (8) side by side; `VIBE_NPC_CAM=car<k>,<m>,<deg>,<h>` puts the eye beside a driving NPC car of kind k.
- Tuned by numbers, not driven: the handling, top speeds and gear changes of the six were not measured (`VIBE_TEST_JEEP_PERF`), the sounds not heard.

## Cars: off-road springs, grip by the ground; damage - scratches, pieces that come off, dents (2026-11-27)

After a study of the reference off-road game's car physics (its plan A, E, C, D; its full node-and-beam car, F, is not built). Jolt's vehicle stays the car; the rest is added to it.

**A. Off-road springs and grip** (`init_jeep` "OFF-ROAD, 2026-11-27", `jeep_tick` "THE GROUND UNDER EACH WHEEL" / "AIR CONTROL", `PhysicsWorld::VehicleDesc` `long_travel`, `bump_stop`, `load_sensitivity`, `flat_slide`, `air_control`; `VehicleImpl::Extra`, the tyre impulse callback in `physics_world.cpp`).
- Every kind: progressive bump stops (a force over the last third of the bump travel, rising as the square), tyres that grip a little less per newton the harder they are pressed (grip ~ load^0.9: weight thrown onto the outer wheels in a bend is worth less than the inner ones lose), a quarter more bump travel for the road cars, a little air control (no wheel down: the throttle tips the nose down, the brake up, the steering turns it).
- The off-road kinds (jeep, pickup, SUV, truck): long travel - 0.62 x the wheel's radius up, 0.22 down - on springs softer by a quarter (Jolt's `mSuspensionPreloadLength`: the spring is preloaded so it stands at its rest length with only the droop travel left, a soft spring that does not sag), damping 0.42, anti-roll bars at 0.45, wheels 30 % heavier, tyres that hold their grip past the peak, full air control. The road cars keep their springs and damping: the snappy handling on the road is unchanged.
- **The ground under each wheel**, every frame, followed over ~0.15 s: road / paving / a deck 1.0 grip, no drag; off them the natural ground - sand by the water (under 1.8 m above it) 0.68 and a drag of 0.10 x the wheel's weight, snow in winter 0.52 / 0.045, rock and scree where it is steep (slope normal under 0.8) 0.86 / 0.012, grass and dirt 0.80 / 0.035. The drag acts at the tyre against the motion (`vehicle_set_surface`).
- `VIBE_CAR_OFFROAD=0` (or `VIBE_CAR_TUNE=old`): none of it. `VIBE_LOG_CAR_SURFACE=1`: what each wheel is on, its grip, the speed, the springs - every second.

**E, C, D. Damage** (`engine/car_damage.h/.cpp`: the maths, no engine, `tests/test_car_damage.cpp`; `vk_engine/car_damage.cpp`: the engine's side; state `vk_engine/state/car_damage.h`; `JeepState` moved to `vk_engine/state/jeep.h` so both files see it).
- **Blows**: the simulated car's body reports its contacts (`PhysicsWorld::vehicle_take_contacts`, a Jolt contact listener on the car's body: where, the way out, the speed they met at and slid at). A contact that begins is a blow (from 1 m/s), one that goes on a scrape (taken every 0.1 s). A blow between two cars is dealt by `cars_collide` to both, by the speed they met at (the physics' own contact only sees what is left after that blow's push), at the point of each car's outline nearest the other. NPC cars are not damaged.
- **The cage** (D): 32 points round the body (8 stations nose to tail, sill and roof, left and right, fitted to the body's own width and height at each) and 160 beams. A blow over 2.5 m/s pushes the points within 1 - 1.8 m in by up to 0.5 m ((1 - d/r)^2); a beam strained past 1.5 % keeps the excess (its rest length moves; 0.5 - 1.5 x its length as built), the rest springs back; points further than 1.6 x the reach hold still; no point moves more than 0.6 m. Toughness: truck 2, jeep 1.4, pickup / SUV / van 1.2, the rest 1.
- **The skin bound to it**: every vertex of the bending parts (the body, the doors, the pieces) to the three cage triangles nearest it, fixed co-ordinates in each triangle's frame, weighted by 1 / (d^2 + 0.02); the vertex and its normal go with the triangles. Bound once per kind on a worker thread at its first blow (60 ms for the sports car).
- **Marks** (E): up to 24 a car, each a small dent of its own (to 9 cm, finer than the cage) and scratched paint (0 .. 1), merged when close. A scratch reaches the shader as the length of the vertex normal (1 clean .. 2 to the primer) of a part drawn with `tex_params.w = -2` (`jeep_draw_w`, `castle_mesh.cpp`); `cube.frag` "A DAMAGED CAR" draws level streaks of grey primer and bright bare metal, matt. Dirt is not done.
- **Pieces** (C): the models are one skin with the panel gaps drawn on it, so the pieces are cut out of `body.mesh` at load by a rule on each triangle's middle from the car's own numbers (`car_damage::piece_of`: wheels, seat, steering hub, collision boxes, the bonnet's top found from the mesh) - the front doors (as before), front and rear bumper, bonnet (where the rule finds one: every kind but the SUV, the van and the truck), the mirrors. No Blender script was changed. Each piece has hit points (mirror 22, bumper 90, bonnet 110, door 150); a blow takes 10 per m/s over 2 within 0.7 m of the piece's box; under half it hangs loose (`car_piece_m`: bumper and bonnet tip, mirror droops, door ajar); at none it falls off - a box of the physics with the piece drawn on it, thrown out from the car, 40 s, then it lies where it is (gone beyond 250 m or under the ground). The car drives on without it.
- **Wheel alignment**: the cage's bend near the front wheels turns the steering a little (`car_steer_bias`, at most 6 % of the lock).
- **The meshes**: a damaged car gets its own copies of its bending parts (the kind's are shared with the NPC traffic and the copies made from it: `car_damage_restore`), two sets: the vertices are bent on a worker thread from a copy of the damage, written into the set not shown with its ray-tracing structures in a submit of their own, and shown once its fence says the GPU is done; a set is written again only 5 frames after it was last shown. Only within 400 m, at most every 0.25 s. The ray-traced shadows and reflections see the dents and the missing pieces too (`car_damage_signature` is in the ray-tracing structure's signature).
- **Network** (protocol 15, `net::Session::send_car_damage` / `take_car_damage`, message 8, reliable, the host passes a client's on): the machine that simulates a car (or has taken it over: `net_mine`) sends its whole damage (`car_damage::encode`: hit points, the cage's points in cm, the marks; 15 bytes + 3 a point + 11 a mark, 375 at most) when it changes - at most 4 times a second - and every 5 s for late joiners. Another machine sets it (`car_damage_receive`) and makes its own fallen pieces.
- **Cost**: a car never struck has no entry and costs nothing. Measured (sports car, pickup, jeep; RTX 4080): binding 60 ms on a worker once per kind; bending 4 - 10 ms on a worker per write; on the main thread 0.5 - 1.2 ms per write; the whole per-frame tick, averaged over 300 frames: 0.02 ms with one damaged parked car (the saloon after the test blows, one write in the window). GPU memory: two sets of a car's bending parts (~3 - 4 MB of vertices each, plus their ray-tracing structures). The pieces add 15 - 35 drawn parts a car.
- Hooks: `VIBE_LOG_CAR_DAMAGE=1` (every blow, every piece that falls, every write with its timings, the cost every 300 frames), `VIBE_TEST_CAR_HITS=<car>[,<frame>]` (a set of blows to that car: the front left corner, the right flank scraped, the left mirror, the rear), `VIBE_NO_CAR_DAMAGE=1`, `VIBE_NO_CAR_PIECES=1` (no pieces cut out).

## Cars driven by the cage (2026-11-27, plan F)

The car's mass lives in its cage - the same 32 points and 160 beams the damage uses (`car_damage::build_cage`) - and the cage is simulated instead of Jolt's rigid vehicle (`engine/cage_car.h/.cpp`, no Jolt in it; `PhysicsWorld` drives it: `VehicleDesc::cage`, `cage_step` in `step()`, `VehicleImpl::CageWorld`). Every `vehicle_*` call works for both; the rigid vehicle stays the fallback.
- **The integrator**: the step is cut into substeps of about 1/1440 s (any frame time; at most 96 a step). In each: the rigid frame from the points (centre of mass; the best-fitting rotation by polar decomposition, warm-started; velocity and spin); the wheels - spring, damper, progressive bump stop, hard stop, anti-roll bars, preload for the long-travel kinds - and the tyres as impulses at the wheel's two cage points, limited by the friction circle (Coulomb: no stiff slip curve; the moment of acting at the ground, not at the points, is put on the whole cage - what rolls the body in a bend); the drivetrain (engine curve, clutch slip below the bite, automatic box by `shift_up_rpm` / `shift_down_rpm`, open differentials split by `front_drive`, brakes, handbrake, engine braking, burnout); gravity and the air; then a position step with the beams and the body's contacts as constraints with compliance (XPBD: a stiff beam is a small compliance, not a large force - stiff chassis and stiff springs cannot blow it up), velocities from the positions, friction at the contacts, and the chassis' damping (what moves against the rigid motion dies away at `chassis_damp`). The points are kept relative to an origin moved to the centre of mass every step: 2 km from home a float holds only a tenth of a millimetre, less than a substep's movement at a crawl - the car could not start (found and fixed: "the cage car drives as well 2 km from the origin").
- **The world**: once a step one Jolt query of the car's collision boxes at the cage's pose (the ground, its patch, obstacles, rock meshes, other cars; not loose things - so a car's own fallen pieces do not stop or damage it) held as contact planes over the substeps, and a ray down from each wheel's mount (the rigid vehicle's wheel filter: not rails, not other cars). Jolt keeps a kinematic body of the car's boxes moved to the cage's pose, so bolts, crates, bodies and debris meet the car.
- **Wheel mounts** move with the chassis' flex only a quarter of the way from the rigid frame (`mount_of`): a dent turns a wheel a little. A dent from the damage (`car_damage_tick`) sets the cage's beams and points to the damaged shape at once (`vehicle_set_cage_shape`), so it carries on bent.
- **Per kind** (`npc/car_handling.h`, one row each, jeep first): chassis stiffness and damping, spring frequency, damping, travel up / down (shares of the wheel's radius), long travel, anti-roll, centre of mass height, front share. The masses of the points are set so the centre of mass is where the row says (within 0.25 - 4 x the mean point mass). Off-road kinds: soft chassis (6e6 - 1.5e7 N/m), 1.15 - 1.35 Hz, long preloaded travel; sports car 2e8 N/m, 2.7 Hz, short travel, 11000 anti-roll; roadster 1.2e8, 2.4 Hz.
- **Switch**: `VIBE_CAR_CAGE` unset / `1`: the kinds whose row says `on` (all ten now); `all`; `0`: the rigid vehicle for every car; a list (`jeep,sportscar`). `VIBE_LOG_CAR_RIDE=1`: every second the most roll and pitch, the springs' range, the most sideways g, the share of time with four wheels down, the cage's cost a frame. `VIBE_LOG_CAGE=1`: the cage's own state (contacts, loads, spins, input).
- **Network**: unchanged (the rigid pose from the cage is what is sent; the cage's shape goes with the damage message): no protocol change.
- **Measured** (RTX 4080 machine, the driven car): the cage 0.14 - 0.17 ms of CPU a frame (0.37 in the first second); a parked car is not simulated at all, the driven one sleeps after 1.5 s standing still. Steady full lock from 60 km/h on the launch apron, ran out on to the grass (`VIBE_TEST_JEEP_PERF=2`): jeep 0.69 g average, body roll 4.5 - 5 deg in the steady part (springs 0.24 .. 0.38 m), peak 8 deg; sports car 1.14 g average (the grass's grip), roll 0.7 - 0.8 deg steady (springs 0.188 .. 0.210 m), stable with its stiff settings; the truck stable likewise. A jeep that struck something at 52 km/h (8 g across, a spring at 0.03 m) rolled 33 deg and came back on its wheels.
- Tests: `tests/test_cage_car.cpp` (stands; stiff beams 1e10 N/m and 3.2 Hz springs at 1/30 and 1/15 s steps; dropped and slammed into the ground at 25 m/s spinning; drives and turns the right way and stops; sleeps and wakes; drives 2 km from the origin).
- Not done: the drawn body is rigid (the chassis' flex acts on the wheels' loads and mounts, it is not seen); the rigid vehicle's gearbox logic is not used (the cage has its own simpler automatic: no clutch model beyond slip below the bite, no limited-slip differentials); the eight kinds other than the jeep and the sports car were not driven, the truck once for stability, not driven.

**Damage tidy-up of the same day**: the skin's binding weights a cage triangle to nothing as it stops being one of the three nearest (no seams where the set changes: dents are rounded creases); a dark panel behind each piece that can come off is shown once it has (`car_cap_m`; since 2026-12-09 a few real parts instead: "Cars against cars ... what is behind a piece"); the rigid vehicle's contacts with loose bodies (its own fallen pieces) no longer damage it.

### The cage car, second round (2026-11-27, late)
- **Gearbox and differentials**. Both the rigid vehicle and the cage use `VehicleDesc` for pedal-dependent shift speeds, the road speed check and clutch timing. The road must reach the requested upshift speed or 95% of redline, whichever comes first. The cage accounts for each driven tyre's radius and holds the request for 0.1 seconds. Drive cuts for `shift_time`, then the clutch engages over another 70% of that time. Traction control resumes as the clutch bites. The limited-slip ratios default to 1.6 across an axle and 1.5 between axles. See [shifting and wheel damage](../vehicle_dynamics.md#shifting-and-wheel-damage).
- **Tyres**: past the grip's peak a sliding tyre loses up to `slide_drop` of its grip (0.08 - 0.15 by kind, `npc/car_handling.h`) as its patch slides 0.6 .. 4 m/s, and gets it back as the slide slows. What a spinning or locked wheel spends along takes at most 45 % of what it holds across, and along it always has at least 55 % (as the rigid vehicle's tyre callback) - with the full friction circle a saloon at full throttle in second gear spun on the straight and rolled over.
- **Speed-sensitive damping**: `damping_speed` (0 - 0.6 by kind): the springs' damping grows by that share up to 30 m/s.
- **The drawn body flexes**: the parts of the simulated car's body (not wheels, not the steering wheel) are drawn with `tex_params.w` -3 / -4 and `cube.vert` "A DRIVEN CAR'S LIVE FLEX" bends them by `scene.car_flex` (scene UBO, +16 bytes: x twist rad/m, y bend m/m2, z / w the axis): the cage's own twist and bend (`Car::compute_flex`, fitted over its stations) plus the twist the axles' articulation puts into a frame ((FL - FR) - (RL - RR) of the springs), times the kind's `flex_show`, held to 3.4 degrees over 4 m and 4 cm of bend (`jeep_flex`). The depth pre-pass bends them the same way. Shadows and the ray-traced copy stay rigid.
- **Safety in the integrator**: what is inside the ground at a substep's start is pushed out at 4 m/s at most; a wheel's force is held to 8 x its weight - a car put into the ground or landing past its stops is not fired off (it was: 43 m/s; test "a cage car put deep into the ground comes out of it").
- **Dents**: the shading of a bent skin comes from its bent faces (`CarDamageState::vertices`, `group_normals`): each vertex's normal turns as the faces round its place turned, the faces of all parts that meet there (vertices grouped by place to the millimetre and facing to ~20 degrees), so a crease is a rounded fold and a piece's edge and the body beside it shade as one. Scratches have softer blotches. A loose bonnet lifts 0.09 rad (was 0.16). What is left ragged: the edge of the body where a bumper came off is the triangle-by-triangle cut line (the models have no separate bumper; a cut along the modelled seam needs the Blender scripts to export the parts).
- Test hook: `VIBE_TEST_JEEP_AT=road,<metres>` stands the simulated car on the course that far along, in its right-hand lane, facing along it (with `VIBE_TEST_JEEP=<x>,9` it then drives the course; `VIBE_NO_NPC=1` keeps the traffic out of the autopilot's way - it does not avoid other cars).
- Measured on the coast course (autopilot, no traffic, 22 s from `road,2000` at ~100 km/h): every kind stable, four wheels down all the time; roll at most 1.2 - 1.6 deg, springs' range sports car 0.189 - 0.209 m, saloon 0.215 - 0.261, jeep 0.251 - 0.361, truck 0.297 - 0.474 (the course is gentle: 0.06 g; 0.11 g at 130 km/h from `road,5000`). Full lock from 60 km/h on the asphalt (`road,5000`, `VIBE_TEST_JEEP_PERF=2`): sports car 1.55 g with 3.7 deg roll while on the road; it then slides off the road on to the verge and the grass and is tripped there (roll up to 44 deg, back on its wheels); jeep 0.9 g at 4.6 deg on the road, 13 deg once off it. With traffic the autopilot runs into the NPC cars (it does not avoid them).

### The cage car that shook harder and harder after a crash (2026-11-27, night)
- **Cause**: the damage pushed its own dents into the simulation (`car_damage_tick` -> `vehicle_set_cage_shape` after every changed blow): the cage's points jumped to the damage's shape and its beams took the damage's yielded rest lengths. Those lengths come out of the damage's relaxation with points held still and clamps, and are not one shape the points can take: stiff beams then fought each other every substep, and the position-based step turned the fight into motion - a car lying against something was struck again by its own contact, dented again, and shook harder until it was thrown off. Reproduced in `tests/test_cage_crash.cpp` (blows at 10 - 40 m/s into a wall, a corner, a wedge, a rail; stiff and soft cars): energy after the blow 0.65 MJ, later 39 MJ, peak speed after the blow up to 21 m/s.
- **Fixed at the root**: the cage-driven car's dents are its own - a beam strained past 3 % keeps the excess in the simulation (`Car::substep`, energy gone as a bent panel's), and the damage reads the bent shape back (`vehicle_take_cage_bent` -> the damage's cage: drawn and sent from there); the damage no longer bends the simulated car's cage (`car_damage::hit(..., bend = false)` for it; marks, pieces and hit points as before). A dented car made in the physics starts in its shape (`jeep_spawn`), and `set_shape` gives the beams the shape's own lengths (always one shape). Two more sources of energy found by the same tests and removed: a contact pushing a point out of a penetration left it moving out at up to 2 m/s (now no faster than it moved before the substep: no bounce, no push-out speed), and the push-out itself was 4 m/s (a lift of metres - height, energy - in half a second; now 1.5 m/s). A blow is "fresh" only where the body did not touch last step.
- **Safety nets, second line**: the cage's own shaking (its points against its rigid motion) is held under the energy of 2.5 m/s for the whole car (`watchdog()` counts it); a wheel's force at most 8 x its weight; push-out 1.5 m/s; no restitution; nothing not finite (back to the last good pose).
- **Tests** (`[cage_crash]`): 72 crashes (four scenes x clean / bent before / bent + the damage's marks from every contact x 6 random speeds, directions, spins, stiff and soft): the energy (moving, height, springs; not the beams' momentary strain) never rises above its level 0.3 s after the blow, no step adds more than 3 kJ (the most seen 2.6 kJ: what the beams and stops hold for a moment and give back), and every car comes to rest; a car wedged between two boxes narrower than it settles; a hard blow bends the cage for good, a touch does not. Game check: a sports car into a standing jeep at 103 km/h, full throttle on: 22, 27, 12, 17 km/h in the seconds after, then it drives on - no shaking that grows.

### The cage car against the studied car's rules (2026-11-27, late night)
Techniques only - no code or data was taken. "Same" = the same rule; "different" = on purpose, and why.

| The studied car | Ours (`cage_car.cpp`) | |
|---|---|---|
| Points with equal mass | masses set so the centre of mass is where the kind's row says (0.25 - 4 x the mean) | different: our cages are fitted to a body, not drawn for the physics; the centre of mass sets the roll |
| Ground contact per point: push out half the depth each step | the box shape queried once a step, ahead of the step (speculative); a point inside is pushed out at 1.5 m/s at most, one found ahead is stopped at the surface | different: the half-depth push turned penetration into speed (the "harder and harder" bug) |
| Normal speed cancelled with a small rebound | cancelled, no rebound; the push-out leaves no speed | different: a rebound added energy at every substep a car lay in something |
| Coulomb friction with a per-surface mu | Coulomb; on the ground the body's mu is the wheels' surfaces' grip (0.5 x it), rails 0.05 | same (rails deliberately slippery: the rigid car's rule) |
| Per-surface speed bleed (mud, sand drag) | the surface's drag bleeds a sliding body's speed (20 x drag per second) and drags each wheel | same |
| Wheel contact speed = point speed + spin x rolling direction | `tyre_node_speed` (off-road kinds): the wheel's two points' speed; road kinds: the rigid body's | same for off-road; road kinds different: steadier at speed with a stiff shell |
| Coulomb on the slip, fed back into the spin, no slip curve | same; friction circle with wheelspin taking at most 45 % of the side grip | same; the 45 % is the rigid car's rule (a spinning wheel otherwise turned the car round) |
| No grip drop-off | `slide_drop` per kind: 0 off-road (as the study), 0.10 - 0.15 road cars | road kinds different: a slide that is caught, not endless |
| Beams as velocity corrections, 3/8 of the error per step | position corrections with compliance (XPBD), 2 passes a substep, ~1440 substeps/s | different: stays solid with a 2e8 N/m sports shell at any frame rate |
| Over the yield the rest moves by a quarter of the excess, 0.5 - 1.5 of original | same (yield 1.2 % of length, a quarter of the excess per substep, 0.5 - 1.5) | same |
| Suspension beams: spring + damping, preload, hard min/max | spring-damper with preload (`long_travel`), progressive bump stop, hard stop, droop limit, anti-roll | same (plus the anti-roll bar the rigid car had) |
| Rope / limit beams, welds | none: no kind needs them | not used |
| Engine flywheel, torque curve, engine braking | the engine's inertia on the driven wheels through the clutch by the gearing squared; torque curve; engine braking | same in effect |
| Gearbox shares kinetic energy engine <-> wheels | a change of gear keeps ½ I w² of each driven wheel (its spin changes) | same |
| Locked differential: driven spins pulled to their average | `locked_diff` per kind: off-road kinds locked; road kinds limited-slip (1.6 / 1.5, the rigid car's) | same for off-road; road kinds different on purpose |
| Travel ~0.7 - 0.75 x wheel radius, soft preloaded springs near full droop, heavy wheels, hard stops, slight flex, air control | off-road kinds: 0.55 up + 0.20 down = 0.75 x R, preloaded 1.15 - 1.35 Hz, wheels x1.3, stops, chassis 3e6 - 6e6 N/m, air control (after 0.35 s off the ground) | same |
| Dents: bent beams; wheel alignment bends with them | the cage's own yield; the wheels' mounts follow the bend a quarter of the way | different in degree: a bent car still steers (owner's request) |
| Parts lose HP per beam overload | pieces near an overloaded point lose 600 HP per metre of yield (`car_damage::overload`), plus the blows near them | same, plus the blows |
| Body vertices move 1/4 of the way per frame to the cage-bound place | the drawn cage moves 1/4 of the way per write (4 writes a second) until it is there | different in rate: a write a frame would cost a frame |
| Scratches: up to 32 points painted into the paint texture | up to 24 marks in the vertices (normal length) | different: no unique UVs on our models |

**The study's unknowns, closed where cheap**: the decoded points are in 16.16 fixed point; a car's half-width and half-length come out at ~76 and ~222 units, the wheel radius at 33 units - so one unit is a centimetre, and with gravity 0.09375 units per step squared a step is 9.8 ms: ~100 steps a second (g = 9.8 m/s2). The per-surface grip tables are made at run time and were not read.

### The cage car, fifth round: seams, dents from the physics, tripping, smoke (2026-11-27)
- **Clean seams** (`jeep_load` "CLEAN SEAMS", `split_by_plane`): a part that comes off (bumpers, bonnet, doors, boot, wings) is cut out of the body mesh at load along exact planes through its region box - triangles crossing a plane are split, not given whole to one side - and the hole behind it gets a dark panel (the caps). The Blender scripts were not changed and the assets were not regenerated: the cut is made on the exported single body mesh at load. `VIBE_NO_CLEAN_SEAMS=1`: the old per-triangle assignment.
- **Doors as solid things** (2026-12-22, `engine/car_door.h/.cpp`, called by `jeep_load` after the clean seams): the models are one hull - a skin and the cabin's lining a few centimetres inside it - so a door cut out by its box alone showed the open hollow at its edges and in the opening, took the outer part of the windscreen pillar and the roof's edge along (the pillar looked bent as the door swung), and split a pane that leans in past the box. Now, for every kind with hinged doors, from the mesh alone: below the window's lower edge ("the waist", read from the pane; from the gap in the skin when there is no glass) everything in the box is the door; above it only the pane is, whole; the frame stays on the car. The door's four edges are closed between skin and lining, a lining is made where the model has none (or fetched from just inside the box), and the opening gets the same faces the other way round plus a rubber seal. The dark sill and pillar boxes behind a lost door (`car_inner_parts.h`) are not used then. Parts, draws and the damage model are as before (the new faces go into the paint, lining and rubber groups). `JeepState::door_top` keeps the old height for the hand on the handle. One result per model (`g_door_cache`). Test: `tests/test_car_door.cpp` `[car_door]`, every car in `assets/`. Hooks: `VIBE_NO_SOLID_DOORS=1` (as before), `VIBE_TEST_DOORS=<0..1>` (all doors held open).
- **Dents from the physics cage**: the blow's dent from the damage (`car_damage::hit`) is handed to the simulated cage as a change of shape over 0.25 s (`Car::morph_to`: points moved, no speed given, the beams' rest lengths follow) - the cage's own yield alone gave dents of a few centimetres. A car striking a simulated car crushes it where it struck (`local_impulse`, weights (1 - d/r)^2). Contacts are speculative (Jolt's `mMaxSeparationDistance` grown with the speed), so a fast car is stopped at the surface, not found metres inside. After a blow the watchdog is off for 0.3 s (`blow_t_`) so the crumple is not damped away. Yield 1.2 % of a beam's length.
- **Tripping**: a slide off the road onto grass does not trip a car (unit test `Verge`: at most 4 deg); the 44 deg case was the car leaving a ~10 m embankment with air control turning it. Air control now begins only after 0.35 s with no wheel down, and the road kinds have 0.3 of it.
- **Tyre smoke that stayed for ever**: the puffs aged only in `jeep_marks`, which runs for the car simulated here and for a remote car when its state comes in - the smoke of a car left behind (another car taken, a remote car whose states stopped) stood in the air for ever. The puffs now age for every car every frame in `jeep_after_sim`; `jeep_marks` only makes them. A sleeping cage car also reports its wheels' spin as zero (`Car::step`), so a parked car makes no smoke. `VIBE_LOG_JEEP=1` logs the count once a second.
- Test hooks: `VIBE_TEST_CAR_SLAM=<frame>[,<m/s>]` (a side hit), `VIBE_TEST_JEEP_LIFT=<s>` (foot off the throttle after s seconds: the change up on lifting off).

### The cage car's limits: rolls, top speeds, the handbrake, the skid pad (2026-12-05)

Tests: `tests/test_car_limits.cpp` ([car_limits]: [car_top], [car_hand], [car_roll]) on the game's kinds (the numbers of `init_jeep` copied in, as the other car tests do); the comparison bench ([car_compare], `tests/test_car_compare.cpp`) before and after.

- **Rolls: the round outline** (`cage_car::outline`, `outline_points`, `Car::contact_points_world`; VIBE_OLD_OUTLINE=1: off). The cage has four corners per station, a box in section: a box that rolls swaps the edge it turns about at every face, each swap an inelastic blow - landing flat on the roof took two thirds of the roll rate, and a saloon thrown rolling at 60 km/h stopped on its roof after 0.56 of a turn. Over the cabin (the stations whose roof is within 15 cm of the top) five points a station are added: the belt line either side (the lower corner's width, 40 % of the way up) and three points of the roof's crown (4 cm over the roof's corners at the middle: the mesh's top). Each is a fixed mix of its station's corners plus an offset in the car's frame, so it follows dents. The game: `vehicle_create` adds a convex hull of the cabin stations' corners and these points to the car's Jolt shape (the boxes stay). The tests' worlds that roll or land a car (compare, hits, landing, limits) collide `contact_points_world()`; the others still the corners. Bonnet and boot are left as they were, so head-on and rear blows meet the same points. Numbers: the saloon thrown at 60 0.56 -> 0.99 turns (over the roof back onto its wheels), the jeep 0.26 -> 0.01 (it falls back from its side now); a 15 cm kerb at 100 km/h rolls the saloon 2.3, the banger 3.5, the jeep 2.8, the van 2.9 turns. Left: a roll that comes back onto its wheels ends there - the leading wheels' spring and the tyre's friction under the scaled grip (`mu_` x 9.81 / 14.2) take the roll out; the matched car's thrown roll is 0.6 - 1.0 turns against the reference's 2.2, and which of the two it is turns on small changes (it lands on the roof or on the wheels).
- **Top speeds: rolling resistance, gearing and the kinds' engines** (VIBE_OLD_ROLLING=1: no rolling resistance). A tyre rolling on the road had no resistance at all (the ground rows' `rolling` is for sand and mud): only the air held a car, and the saloon's 212 kW on a long axle against its CdA of 0.62 m2 went 287 km/h. Now a torque against each wheel's spin of Crr x the real weight it carries (load x 9.81 / gravity, as the grip) x its radius, Crr the usual road tyre's at 2.5 bar: 0.005 + (0.01 + 0.0095 (v / 100 km/h)^2) / 2.5 (0.009 at a crawl, 0.013 at 100, 0.024 at 200) - both tyre models. On loose ground (a ground row with `rolling` > 0) the soil's drag is the whole rolling resistance, never both: added on top, a rear wheel spinning at 300 km/h on the bench's gravel pad met Crr 0.03 more and the matched car drifted where the reference's holds (pad_gravel_us 0.22 -> -14 deg/g). The top speed is set by the gearing first: the final drive puts the engine's red line (where its torque ends) at the speed such a car does in top gear, with the air and the tyres taking it close to there; the engines keep a power such a car has. `init_jeep` (dated): saloon 430 -> 285 Nm with its peak higher (0.45 -> 0.60: 212 -> 150 kW), axle 3.5 -> 5.5 (204 km/h at its red line in sixth, 0-100 8.1 s); jeep the default 310 -> 210 Nm (103 -> 70 kW, a flat four of the old kind), axle 4.4 -> 5.6 (124 km/h, 12.8 s); banger 470 -> 280 Nm (233 -> 139 kW), axle 3.90 -> 4.10 (179, 7.3 s); muscle 600 -> 490 Nm (229 kW), axle 3.31 -> 2.90, drag 0.50 -> 0.58 (CdA 0.95 m2; 243 by the air, 5.8 s); truck 1250 -> 430 Nm (396 -> 136 kW), axle 4.9 -> 8.5 (105, 26 s); tipper 1600 -> 800 Nm (340 -> 170 kW, a 7.5 t lorry's; 102 at its red line, 30 s). No speed is capped anywhere. The unnamed kinds were not touched and now meet the tyres too (sports car 325, estate 268, hatchback 254, SUV 229, roadster 209, pickup 201, van 173 km/h). The first try cut the engines' torque instead and kept the long axles: right top speeds, but the saloon took 11.5 s to 100 and the truck 56. Checked in [car_top] (top speed, 0-100 and the saloon's power).
- **The handbrake** (VIBE_OLD_HANDBRAKE=1: as before). (a) Its torque on a rear wheel is at most 0.8 of what holds that wheel still at its standing load (grip x load x radius, `hand_max_`): the kinds' 5600 - 7500 Nm were 2 - 4 times that, so the rear axle locked solid at the first touch and a handbrake turn spun the car down to a crawl. (b) While it is pulled on a car whose rear axle is driven (not in a burnout) the clutch is out and the gear is held; let go, the clutch comes in over the shift time - before, the box changed down to first on the stopped wheels and the engine braked the car again after it was let go. (c) A locked differential's pull between the axles is let go while it is pulled (as a rally car's centre coupling): the jeep's and pickup's handbrake stopped the front wheels too, 0.99 g, the full brake. Numbers (80 km/h straight / a handbrake turn at 70 with the wheel at 0.6 of its lock): saloon 0.50 -> 0.46 g (brakes 1.22), slip 37 -> 20 deg, 32 -> 46 km/h at the end; jeep 0.99 -> 0.41 g; the inner rear wheel locks in the turn (spin 0.01 of rolling; on the locked rear axles of jeep and pickup it drags at 0.3 - 0.4). On a straight the rear wheels drag but keep turning.
- **The skid pad** (measured, not changed). The bench's `pad_g` is the best 1 s mean on the circle, and a car that spins at the end reads high in the half second its tail swings out; `pad_ss_g` (2026-12-05, `tests/car_compare_drive.h`) takes only windows in which the slip angle moved less than a degree, ended a second or more before the run did. The reference: pad_g 1.356 / pad_ss_g 1.06 on the road, 1.016 / 1.016 on gravel, 0.859 / 0.799 on mud - its 1.36 is the start of a spin, it holds 1.06. The matched car: 1.226 / 1.199, 1.020 / 1.019, 0.935 / 0.934 - steady it holds more than the reference on the road and the mud and the same on gravel, so there is nothing to raise. Measured on the way: without the stability helper (VIBE_CAR_STAB=0) it spins at about 1.0 g, its rear axle letting go first; tried and not kept: the helper's band 0.6 - 4 m/s, its cap 3 - 12, an angle-based band, the helper as a force at the rear axle, and a slide catch that damps only the turning past the steering (the tyre bench's muscle car and the 4wd saloon's lift-off went past their limits).
- **The body's own grip on the ground (2026-12-07; the owner: "when the car jumps and hits the ground, less sliding, more friction, so the nose sticks and the car flips; same sideways")** (`cage_car.h` `body_grip_mu`, `Car::step` where the contacts are held; settings key `car_body_grip`, 1 the rule, 0 as before, read live by `jeep_tick`). Before, a body point on the ground gripped with the tyres' surface share x the ground's 0.5 - about 0.5 on the road, less off it - so a nose or a sill that landed slid off like on ice. Now a contact facing up (n.y >= 0.5, not a car, not an obstacle; standing faces keep their 0.25 and car-on-car its 0.10) grips by the surface: 0.9 g^1.5 from the wheels' surface grip g (road 0.9, rock 0.72, grass 0.64, sand 0.5 with its drag as before, snow 0.34); a panel lying square on the ground (within ~12 deg of a face of the car: roof, door, floor) 0.7 of that; and a point that struck at more than 2 m/s DIGS IN: + up to 1.0 (full at 8 m/s), per cage point, fading over 0.4 s. Still Coulomb (limited by the contact's push, `corr/h`) and only taking sliding speed away: no energy in, no bounce. Measured (`tests/test_cage_car.cpp` "[body_grip]", the box car, ground friction 0.5): nose first at 55 deg, 14 m/s: slid 42 m and fell back on its wheels -> over its nose, 4.4 m, at rest in 1.3 s; on its side at 60 deg, 12 m/s toward the low side: slid 5.5 m back onto its wheels -> rolled over, 2.8 m; on its roof at 12 m/s: 9.1 -> 7.2 m, at rest in 1.3 s. [cage_car], [car_landing], [car_roll], [cage_crash], [car_hits], [car_limits] pass unchanged. In the game (`VIBE_TEST_LAND=600,nose3,60;side2,45`, the jeep): the nose-dive tips to 73 deg (was 40) and falls back; side2 tips to 66 deg (was 55) and falls back - the tall jeep with its wheels outside the body does not go over at these speeds; the saloon's nose-dive (`VIBE_TEST_CAR=2`) stands it on its nose - in one run to 69 deg and back, in another over onto its roof (build/trshot/grip_cmp.mp4) - where before it pitched 21 deg and drove on. The test's "came down" waits for a wheel, so after a flip its log line understates it. Not covered: at 35 - 50 deg of roll its WHEELS land first (they hang below the sill), and a tyre landing sideways is the tyre model's - it slides back onto its wheels as before; a nose at 40 deg lands with its front wheels and needs ~18 m/s to go over. Hook: `VIBE_TEST_LAND` gained `side<h>` (rolled 55 deg, thrown sideways), and nose/side log how far the car went from where it came down and whether it went over.

### Car damage where the blow lands (2026-11-27, late: "only doors fall off")
- **Why the doors fell off**: a piece lost hit points by blows within 0.7 m of its BOX and by the cage's yield at points within 0.3 m of its box. A door's box runs from the front wheel arch to behind the seat, sill to roof, so the two doors' padded boxes held half the cage's points: every hard crash - which strains the long beams the whole length of the car - and most blows anywhere along the side charged the doors, while a bumper's small low box was missed by contacts at 0.6 m. And a blow reached up to 1.8 m (radius 1 + 0.05 x closing).
- **Now** (`car_damage.cpp` `anchors`, `hit`, `overload`): a piece is HELD at its own places - doors two hinges down the front edge and the latch, bonnet two hinges at the windscreen and the front latch, boot lid / tailgate two hinges at the top and the latch low at the back, bumpers three mounts across, wings their top edge and the front panel, mirrors their foot. Only a blow within `kAnchorReach` (0.45 m, weight 1 - (d/r)^2) of the line from where it landed to where its crush stopped, or the cage's yield within 0.6 m of one, costs the piece; a blow on the panel dents it where it is. Under half its points a piece hangs: a door ajar, the bonnet's front up 17 degrees (past 90 km/h the wind tears a loose bonnet off within a second or two), the boot lid's back edge up, a wing's foot out, a bumper's nose down.
- **New pieces**: the boot lid (a lid on a deck: saloon, sports car, roadster) or tailgate (the others; not the jeep), and the two front wings; eleven pieces, `lost` 16 bits, the wire's format 2. Cut at load along their planes like the others (CLEAN SEAMS), with a dark panel behind each.
- **The dent goes the way of the blow**: the cage's points move along the blow's direction, by distance measured with the part across the blow counted 0.4 (a blow spreads over the face it lands on; the cage has points only at a face's corners), reach 0.75 + 0.035 x closing, at most 1.5 m.
- Tests `tests/test_car_damage_where.cpp`: frontal at 25 m/s (the most movement in the front third, the mean within 30 degrees of the blow, nothing pulled out the other way, the doors, boot, rear bumper and mirrors untouched, the bumper off, the bonnet's latch hit); a side blow (the most at the door, the left side moved twice the right, the door dented not off, the far side and ends untouched); a rear blow (the rear third, bumper and boot hit, the front untouched); dropped on the roof (the roof down more than twice the sills, pillars shorter); every piece comes off by blows at its own hinge or mount and keeps all its points under four blows at 28 m/s at the far end. `[cage_crash]`: the morph's step allowance is 20 kJ now (the face-spread dents move more points at once).
- Test hooks: `VIBE_TEST_CAR_SLAM=<frame>,<m/s>,<way>` (0 a T-bone into the door, 1 a rear hit, 2 a frontal), `VIBE_TEST_CAR_DROP=<frame>[,<m>]` (dropped upside down on its roof); `PhysicsWorld::vehicle_teleport` takes a roll.
- Not done: glass does not break; the roof crush in a 3 m drop is ~0.15 m (the cage has no point in the middle of the roof); no wheel comes off.

## Getting in and out of a car; a passenger who shoots (2026-11-27)
- **The sequence** (`engine/car_entry.h/.cpp`, plain numbers, `tests/test_car_entry.cpp`; the engine side `vk_engine/car_entry.cpp`, state `vk_engine/state/car_entry.h`): in - walk to the door (from where the key was pressed; 0.3 - 1.4 s), the rear hand to the handle (0.30 s), the door swung by it to 0.6 while the body steps back (0.45 s), round its edge into the gap beside the seat as the door swings fully open (0.45 s), the step in (the cooked `car_enter` clip, its hips warped onto this car's seat, `t_in` by kind), the door pulled shut by the hand on its pull (0.45 s), the hands to the wheel (0.30 s). Out is the reverse (`car_exit`, warped from the seat, ending outside). Saloon: in 4.1 s from 2.7 m away, out 2.7 s. The door's angle follows the hand (`JeepState::door_drive`, drawn by `jeep_place`).
- **Per kind** (`npc/car_handling.h` `kCarEntry`, next to the handling rows): variant (0 open-sided jeep: no door, 1 low - a hand on the roof's edge, 2 normal - a hand on the door's top, 3 high - the grab handle, 4 the truck's climb), door opening angle, handle height, step-in time, and the passenger's lean. The car's own measures come from its model at load: the door's hinge, front and back edges, sill and top (the cut-out door piece), the seat's hip (`hip_driver`), the roof (collision boxes); `VIBE_LOG_ENTRY=1` prints them.
- **Which door**: the driver's; the passenger's and along the seat (a slide phase, 0.7 s) when the player stands on that side or the driver's door is blocked (the step-in place or the door's swing inside a wall's box, another car, or ground 0.7 m over the floor). Both blocked, the car on its side or roof, killed at the wheel, the car taken over (`jeep_use(true)`), or `VIBE_NO_ENTRY=1`: in or out at once, as before. A door that has come off, or the jeep: no door phases.
- **The camera** is in the body's head (last frame's head joint), the view eased to what the plan looks at (the handle, the seat, ahead); eased in from the view before over 0.35 s; at the end the chase view starts at the head and flies out to its place. No controls while it runs; the car cannot be driven until the hands are on the wheel. The use key again, or a shot that strikes, makes it three times quicker. HUD mode `Boarding` (no weapon, no crosshair).
- **Animation** (2026-12-28; `docs/animation/actions.md`, "Into and out of a car"): eight clips of our own, in and out for a normal, a low, a high car and a truck (`car_motion.qanim`, `entry_clip`), their hips warped onto this car's seat; the hands by the hold layer on what is really there: the handle, then the open door's panel edge near the hinge (`door_edge`), the inner pull, the grab handle of a high car on the way in and out (`grab_handle`). The legs step back round the door at a walk, as long as that takes (`round_time`). Between the body's feet and the seat's place the animator is told that the frame moved (`frame_shift_on`), and a warp that begins an action is not counted twice (`character_animator.cpp action`): without that the body was gone for a moment, or stood behind the seat.
- **The city's people** (`CarSeatsSys::people_entry`): somebody whose act is getting in or out of a car that is drawn goes by the same plan, its time stretched over the act's; the simulation knows nothing of it.
- **Network** (protocol 16): `Event::CarEntry` (car, side, in/out, slide, the start place) - the others play the same plan for that body and that door.
- **A passenger who shoots** (`car_entry.cpp` "A PASSENGER WHO SHOOTS"): beside another player's driver the gun stays in hand; from the seat it fires in a narrow arc to its side (25 - 155 degrees; the jeep 0 - 180), aiming leans the body out of the window (rolled out by `lean_deg`, the hips slid toward the door by `lean_out`; 0.35 s out, 0.30 back; a reload pulls it in), the eye with the head, the arc then from 15 degrees across the bonnet to 20 past straight back, -50 .. 60 degrees. Leaned out, the head striking a wall's box or another car costs 20 health and pulls the body in for a second. `PackedState::lean` (protocol 16) poses the body leaned out on the others' machines, the gun drawn along the aim and the place a shot finds it at the chest out there. HUD mode `Riding` (weapon HUD and crosshair).
- Hooks: `VIBE_TEST_USE=<frame>[,<frame>]` (in, and out again), `VIBE_TEST_ENTRY_AT=<s>` (held there), `VIBE_TEST_ENTRY_CAM=<x>,<y>,<z>` (a view from outside), `VIBE_TEST_ENTRY_SIDE=1`, `VIBE_TEST_RIDE_IN=<car>[,<frame>]` (a passenger of a car nobody drives), `VIBE_TEST_RIDE_LEAN=1`, `VIBE_TEST_RIDE_AIM=<deg>,<deg>`, `VIBE_TEST_RIDE_CAM=<x>,<y>,<z>`.
- Not done: no side window winds down or breaks (the glass is part of the body mesh); the local passenger's gun is not drawn in a view from outside (the first-person weapon is); the exit by the passenger's door with a slide; the pickup bed; a passenger of the NPC world.

## Every road vehicle can be driven (2026-12-01)

The owner: "make sure we can drive every car, also from NPCs". Getting in is the same Use key and the same
three steps as before (jeep.cpp "EVERY CAR CAN BE DRIVEN": ask - `npc_take_car`, decide - `npc_host_take`,
make - `npc_car_make`), now for every vehicle that is shown as an NPC car and stands or barely rolls
(`npc::kTakeSpeed`, 1.5 m/s - a car on the road stops for somebody on foot in its lane):
- **The NPC world's cars** (traffic, the station's, parked ones): as before. Their people are put out and the
  car taken from them is a threat to the crowd (`npc::Threat`, kind Crash, 120 dB at the car: they run).
- **Commuters' cars** (`npc::Commute::can_take / take`, through `npc::World::take_car` for view numbers
  `kMaxAgents .. kMaxViews`): parked at the tower or stopped on the road. The driver runs (the crowd's
  `scared` run): from the road 25 m off to the left, at the car park back into the tower; one at work goes home
  another way when he would come out. The day goes on from home.
- **Ambulances** (`npc::Medic::can_take / take`): its case goes back to the dispatcher (the nearest free one
  takes it), it is out of the service `Medic::kTakenFor` (300 s) far under the world, then a new one stands in
  its bay. Its siren and light bar: **G**, the rebindable "Vehicle function" key (`Action::Vehicle`, in Controls; `car_work_tick`; `police_place` and `siren_audio_tick` show / sound
  them for every players' ambulance with `JeepState::siren` on). Its engine sound is the van's
  (`assets/sounds/engines/ambulance.txt`).
- **Quarry lorries** (`npc::Quarry::can_take / take`): taken with their load; out of the fleet 300 s, then a
  new one comes in by the yard's in-lane. The body: the same **G** raises / lowers it (up in 6 s while it stands, down in
  8 s), the load pours out of the tail past half-way with grit. `quarry_place_loads` draws every players'
  tipper's body from `JeepState::tip / load` (room for every lorry of the fleet to become one). Handling and
  entry rows `tipper` in `npc/car_handling.h` (the truck's ladder frame, cage-driven; the climb into the cab).
- **The shuttle bus** (a twelfth car kind `npc::kBus`, protocol 24; `car_look` now % 21): `tools/bus/make_bus.py`
  also writes its car folder - `body.mesh` (the shuttle with its door shut and, where the front lounge bench was, a
  driver's place: two forward seats, a dashboard over a leg well, pedals, a column), `steering.mesh`, `car.json`
  (seat, hip, pedals, hub, lamps, one collision box, the exits by the driver and at the door); its materials are
  renamed to the cars' (`CAR_MAT`). `bus.mesh` for the NPC bus is unchanged. In the game it is loaded with the
  other kinds (12.5 t, rear-driven, six slow gears, 2800 rpm, the bus's engine sounds; handling row `bus`, a stiff
  shell; entry variant 3, no hinged doors and no bonnet / wing pieces - its damage is the cage's dents) and then
  kept out of `jeep_all_` as `bus_model_`: a taken bus is a new copy of it (`npc_car_make`). It has no lent model,
  so `npc_take_car` reaches the NPC bus's view directly (along its side). `npc::World::take_car` -> `bus_taken`:
  everybody on it gets off by the door at once (at a stop on to his work, elsewhere back on foot to his stop), the
  bus is gone `kBusTakenFor` (300 s) - the service runs one fewer - and `respawn` brings a new bus.
A view that is an ambulance or a lorry: `npc_service_of` (from `medic_->view0` / `quarry_->view0`). A copy of
the host's world hides a taken one at once (`MedicState::gone`, `QuarryState::gone`, `npc_gone_` for the
commuters) until the host's state has it away. A long vehicle is reached anywhere along its side (the nearest
point of its middle line). Paint: an ambulance white, a lorry orange, the military police olive.
When the player gets out the vehicle stays where it is, a players' car (`jeep_all_`) - nothing takes it back.
- **Network: protocol 22**. `NpcCarTaken::agent` is two bytes (the high byte in `Event::b[1]`, at most
  `net::kMaxTakeView`); `CarState::extra` / `PackedCar` (48 bytes): bit 0 the siren, bits 1..4 the body up,
  5..7 the load.
- **Network: protocol 24** adds the bus kind (above).
- Hooks: `VIBE_TEST_ENTER=<car|commuter|ambulance|tipper|bus>[,<frame>[,<throttle>[,<frames>]]]` - the player is
  put beside the nearest one that stands, at its door 70 frames later, presses Use, drives (an ambulance with its
  siren, a tipper then raises its body); `[enter] OK <kind>` / `[enter] FAIL <kind>: why`. Not with
  `VIBE_TEST_HOLD`. `VIBE_TEST_CAR_WORK=<frame>`: the driven car's siren on / body up at that frame.
- Tests: `tests/test_medic.cpp` (an ambulance taken: another takes the case, a new one later), `tests/anim/test_net.cpp`
  (a taken view number over one byte crosses the wire).

## Cars, the round of 2026-12-04: who sits in a car, calipers, brake lamps, lorries that steer

- **"A car parked with dozens of people inside" (`npc/commute.cpp` `Commute::kill`, `npc/npc.cpp` `car_leaves`, `npc_world.cpp` `npc_pose`).** Root: a commuter who sits hidden in a car that STANDS (parked at home or in the tower's car park, or waiting at the wheel for a closed road) could not be killed in the NPC world - `kill` refused him - while `npc_pose` had already laid his body down (`corpse_spawn`). The world went on showing him, the next shot laid down another body: one more per shot, all in the one car. Now `kill` takes him (the car stays, nobody drives it away), a second kill of the same man says no, and when the world still refuses somebody for another reason the view is held back for 20 s and the log says who (`[npc] person N fell but the NPC world keeps him`). The other half: a base-world car that leaves the map let go of nobody - its riders are released now. Checked by reading: officers, the bus, medics and lorries (nobody drawn inside), cars taken by a player. `VIBE_LOG_PILE=1`: every 5 s, any car with more than its seats' worth of people or bodies within 2.5 m (`[pile]`). Test: `tests/test_npc.cpp` "whoever the views show in a car can be shot". Not reproduced in the running game (24 simulated minutes at the hospital: no pile without shooting); the mechanism was found by reading and pinned by the test that failed before.
- **"Brake calipers are rotating with wheels" (`engine/car_hub.h`, `jeep.cpp` `jeep_place`, `state/jeep.h` `wheel_hub`).** Root: a wheel is one mesh (`wheel.mesh`: tyre, rim, disc, caliper) drawn with the wheel's matrix, which carries the spin. The parts of the material group `s_caliper` are now drawn in the HUB CARRIER's frame (`car_hub::carrier(wheel, body)`: the wheel's place and axle - steering, camber, travel - with the body's up, no spin). Every car that uses the shared wheel (all kinds, driven and NPC); a wheel that has come off keeps its caliper as it lies. (`VIBE_OLD_CALIPER`, the turning calipers back, was taken out 2026-12-05: it only gave the bug back.) Seen: `build/trshot/car1_wheels.png` (two phases of the wheel, the caliper stays on top; right: the old). Test `[car_hub]`.
- **"When NPC cars drive slow you see brake lights flashing" (`engine/car_lamps.h` `BrakeLamp`, `brake_lamp_step`; `jeep.cpp` `npc_cars_place`).** Root: the lamp was lit from the car's deceleration of ONE frame against a threshold - the far simulation's speed steps and a crawl in a queue cross it many times a second. Now: the deceleration through a low-pass (0.33 s), on at 0.6 m/s2 and off under 0.25 (hysteresis), at least 0.5 s lit, and lit while it stands after braking (a foot on the pedal) until it creeps off. One rule for every NPC vehicle the pool draws (traffic, commuters, police, ambulances, lorries). Measured (`VIBE_LOG_BRAKE=1`, 128 cars shown, per 10 s): the old rule lit a lamp 68 - 82 times, 55 - 64 of them winks under 0.3 s; the new rule 10 - 15 times, none short. `VIBE_OLD_BRAKE_LAMP=1`: as before. Tests `[lamps][brake]`. NOT done: the far simulation's speed controller itself still dithers at a crawl (the lamp no longer shows it).
- **"Dump trucks are sliding sideways when they drive around something" (`npc/lane_shift.h`, `npc/quarry.cpp`, `npc/medic.cpp`).** Root: lorries and ambulances follow a line and keep `lat` metres beside it; `lat` moved at so many metres a SECOND (1.2, and 0.6 standing) while the body faced along the line - a crab, at a standstill purely sideways; and through a corner the eased heading lagged the motion (1.5 m/s across at a yard's mouth). Now `lat` is a function of the way DRIVEN (`lane_shift_step`: its slope limited by the steering's curvature tan(max steer) / wheelbase, planned like a braking distance, nothing moves while standing), and the heading follows from the rear axle being dragged behind the guide point (`drag_rear`: the rear wheels cannot go sideways). A lorry that stands and must get round backs up 5 m first (an ambulance 4) instead of sliding. Tests `[shift]`, and `test_quarry_hole.cpp` asserts under 0.30 m/s across the rear axle round a hole. Not changed: the commuters' far mode and the traffic ring move their offset by time still (small, at speed); a corner of a route can be tighter than a tipper's turning circle (the tail then cuts it, the front wheels are not limited).
- **A sprung body for every NPC vehicle (`npc/car_body.h` `body_tune`, `body_sway_step`; `jeep.cpp` `npc_cars_place`).** The drawn lean and dive of an NPC car were eased numbers. Now roll and pitch are each a mass on springs, tuned from the kind's own suspension numbers (spring rate, damping, height of the centre of mass, anti-roll bar, mass, track, wheelbase - the same the driven car's physics uses), driven by the sideways and lengthwise acceleration of the path, with bump stops: a tipper leans and nods slowly and far (1.3 Hz), a sports car hardly (3.3 Hz). The driven cars already have the full model (`cage_car.cpp`). `VIBE_OLD_NPC_LEAN=1`, `VIBE_LOG_NPC_BODY=1`. Tests `[body]`.
- **The muscle car (`jeep.cpp` "THE MUSCLE CAR'S RIGHT FOOT", its tune).** Root: 640 Nm x 2.52 x 3.55 = 16 kN at rear tyres that hold 8; no throttle easing under 4 m/s and only to 65 % above - more than the tyres hold in the first three gears; the wheels spun at the limiter, the box (which changes by road speed) stayed in first. Measured before (`VIBE_OLD_MUSCLE=1`, `VIBE_TEST_JEEP_RUN`, the coast road from 300 m, a 5 % climb): 6000 rpm for the first 5.5 s, the rear tyres 21 m/s past the road at 0.5 s and still 9 m/s at 55 km/h, 0-100 km/h in 10.8 s. Now the throttle is eased by the rear tyres' SLIP SPEED (1 m/s + 3 % of the speed allowed, down to 15 %), from a standstill too; the pedal goes down over 0.45 s; gears 2.20 / 1.64 / 1.28 / 1.00 on a 3.31 axle, 600 Nm. The handbrake turns the easing off (a slide, a burnout). The engine's sound was never wrong: it follows the engine's speed, which sat at the limiter.
- **Slopes and slides (`cage_car.cpp` "THE WEIGHT ALONG A SLOPE", "A SLIDE CAN BE CAUGHT"; `jeep.cpp` "HILL HOLD").** Root: every car falls at 14.2 m/s2 (2026-11-27, so that it lands sooner), springs and grip sized to match - but on a slope the whole 14.2 pulled it back down, 1.45 times a real car's weight, against a real car's engine. With wheels on the ground the part of the fall ALONG the ground is now the real 9.81's (into the ground and in the air: as before). Unit test `[slope]` (no traction control, 4 s from rest): rear-driven 20 degrees +8 m (before: -3.8 m, it slid back), 23 degrees +4 m, four-wheel-driven 33 degrees +2.9 m (before -7.8 m). Hill hold: no pedal, under 0.8 m/s on more than 3 degrees - the brake holds, lamps dark. A slide: the tyres' grip falls off over 0.8 .. 5.5 m/s of sliding (was 0.6 .. 4), and while tyres slide the turning about the car's up is damped by up to 0.5 / s. `VIBE_OLD_SLOPE=1`, `VIBE_OLD_SLIDE=1`. `VIBE_TEST_JEEP_RUN=<s>[,<pedal>[,<steer>]]` logs a run from rest (`[run]`).
- **"When standing on an NPC car I cannot travel" (`engine/platform_carry.h`, `jeep.cpp` `jeep_player_colliders`, `game_loop.cpp`, `npc_world.cpp` walkers).** Root: a car is boxes to a walker, a floor - but his speed is measured against the world, so the floor slid away under him. Now what he stands on is his frame: each tick he is moved by the rigid motion of the vehicle he stood on (place, turn, climb) before his own step; his own speed is relative to it (he can walk about on a lorry's bed); leaving it he keeps its speed. Any vehicle a walker meets as boxes: NPC cars, lorries, ambulances, parked and other players' cars. And he is not "somebody in the road" while carried: the car under him had braked to 1.2 m/s for him. `VIBE_NO_CARRY=1`, `VIBE_LOG_CARRY=1`, `VIBE_TEST_CARRY=<frame>` (puts the player on the nearest moving NPC car). Tests `[platform]`. Other players standing on a car are still seen as walkers by the host's cars.
- **"Cars stuck inside the exit ramp at the big interchange" (`npc/car_level.h`, `jeep.cpp` `npc_cars_place` `ground_for`; watch: `npc_world.cpp` `VIBE_LOG_STUCK`).** What was found: an NPC car is drawn on the ground under its wheels, and where a deck lies over the land the rule was "the land unless it is more than 2.5 m from the car's own height". Wherever a deck is LESS than 2.5 m over the land the car was therefore drawn on the land beneath: at the foot of the flyover of line 6 (1484, 1690) 2.26 m under the deck, and on the sheets of line 4 (1470, 1590; 1490, 1400; 1470, 1850) 0.31 m into the asphalt - 89 cases in 50 s of watching (`[level]`), and a queue stands exactly at such a foot. Now: of the land and the deck of the line it is on, the one nearer the car's own height (`npc::car_level`, tests `[level]`). `VIBE_OLD_LEVEL=1`: as before; `VIBE_LOG_STUCK=1`: every car that stands 40 s on or by a road, every car that moves more than 0.5 m off its road's surface, and each case the old rule would have drawn under a deck. Honest notes: no picture of a car inside the ramp was caught (the log is the proof); no car that stays stuck in the simulation was found in 4 minutes at six times the speed - cars that stood 40 s on a road were three, all at the gate of the launch site; the `[ride]` flights of metres logged with `VIBE_NPC_FAST` are an artefact of the fast clock (none after it ends); the far simulation's own heights were not changed.

## Every vehicle with wheels is drivable (2026-12-05, protocol 40)

The owner: "drive all cars". What was left after the works vehicles (f5e6c479): the road works' rollers and the airfield's vehicles.
- **The kinds and their state.** Drivable before: the players' cars (jeeps, bangers, the hill track's cars), every car of the traffic and the commuters, the ambulances, the police, the quarry's tippers, the shuttle bus, the works tippers and pickups, the recovery trucks, the aircraft (flown). Drivable now: **the works rollers** (2, `assets/roller`), **the airfield's crash tender** (1, `assets/crashtender`), **refuellers** (2, `assets/refueller`), **tug** (1, `assets/tug`) and its **two cargo trucks** (`assets/truck` in olive; `airfield.cpp` no longer bakes them). Not done: the wheel loaders (quarry x 2, depot x 1: baked, articulated, no car model). Not vehicles to drive: the tow bar, stands, trolleys, the towed compressor, the paddock's trailers, the station's bicycle; tracked, not wheeled: the AA vehicles, the quarry's excavator.
- **The airfield's vehicles** are players' cars from the start, after every other car (the ones before keep their numbers and keys): `tools/airfield/make_vehicles.py` exports each as a car folder (body, wheel / wheel_rear, steering, car.json; its livery the `s_paint` group) and writes `levels/city/airfield/vehicles.spots` (`car <folder> <x> <y> <heading>` in the airfield's Blender frame); `vehicles.mesh` keeps only the tow bar. `jeep.cpp init_jeep` "THE AIRFIELD'S VEHICLES" loads them, `jeep_tick` stands them there. `VIBE_NO_AIRFIELD_CARS=1`: none.
- **The roller** (`tools/works/make_roller_car.pl` from the works' roller meshes): the physics' four wheels are the two halves of each drum (wheel.mesh half a drum); the body is the rear half, the front half (`front.mesh`, car.json `front_pivot`) is drawn turned about the pivot by the articulation that drives the same circle as the steered front wheels (`engine/machine_drive.h` `artic_angle` = 2 atan(tan d / 2), `front_wheel_m`). Its model leaves the players' cars as the recovery truck's does (`g_roller_model`); a works team's roller **in its bay** is taken as the tipper and van are (`npc::Works::can_take(kTeams*2 + kTows + t)`, its driver's view names it: `npc_service_of`). The routine afterwards: the roller is `gone` (not drawn - `works_place`; no obstacle - `works_obstacles`; sent to clients), the team stays in its bays (a team goes out only with all three), a new roller stands in the bay `kTakenBack` (300 s) later when nobody sees the bay. On the wire: `NpcCarTaken::kind = npc::kRoller` (= kCarKinds + 3, its own wire kind; `taken_is_sane` accepts it) - introduced in **protocol 40**. A roller at work (out on a job) is not taken: its driver would have to step down mid-job.
- **A third axle** (the crash tender's and the refuellers' tandems): car.json `axles_extra` (metres behind the rear axle), drawn as the rear wheel of its side moved back (`machine::extra_axle_m`); the physics keeps four wheels. `"doors": 0`, `"pieces": 0` in a car.json: no hinged doors or loose pieces are cut from its body.
- **Handling** (`init_jeep`): roller 10 t, both drums driven, two speeds (12 / 17 km/h), no springs to speak of, steel grip 0.75; tug 8 t of ballast, all-wheel drive, three gears to 26 km/h; refueller 16 t 6x4, the tipper's box; crash tender 18 t 6x6, a big diesel; the trucks the players' truck. Sound sets `assets/sounds/engines/<folder>.txt` (the bus's diesel).
- **[paving 2026-12-05] No tyre-mark tile on paving that is no road line.** `soil_tracks.h` `Paving` (`pads`: `drive_pads_`, hard even where a dirt road's line runs; `cuts`: `home_grass_cuts_` - aprons, runway, the launch pad, forecourts, plots, car parks - hard unless a dirt road runs there), `hard_ground`, `claims_tile(..., on_pad, on_cut)`; `grass_trail.cpp press_at` builds it from the drawing's own rectangles (again when their count changes). Hard = no wear and no tile.
- Tests `tests/test_vehicles_all.cpp` `[machines]` `[vehicles]` `[paving]`: the articulation's circle and drawn wheels, the third axle, each new car.json (wheels on the ground, seat and hub inside, ways out beside), the airfield's spots and unique keys, a roller on the wire, a works roller taken and what the team does, claims_tile on paving.
