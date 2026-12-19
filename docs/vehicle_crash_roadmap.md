# Crash realism and development priorities

## What counts as a convincing crash

A crash should follow from contact location, relative velocity, mass, structural strength and the available room for each part to move. A light glancing hit should scrape paint. A partial overlap with one rail should twist the nose, bend that wheel's mounting points and turn the car. A full overlap should distribute the load to both rails and the firewall. The cabin should survive longer than the ends. A car trapped against a wall should behave differently from a car that can roll away.

The current game derives an eight-section cage from each body. That gives 32 outer points and 160 connections for the standard layout. Each of the 23 bodies, including both Northbank racers, has an estimated cabin span and compression limits for the floor, crossmembers, pillars and folded rails. Five equipment variants extend the pickup and van profiles. See the [fleet impact checks](vehicle_dynamics.md#comparing-fleet-impacts) and [earlier measurements](vehicle_crash_review.md#fleet-verification-16-december). The visual mesh contains many more vertices. Refining those vertices can improve a fold. Independent motion also requires physical attachment points for the wheel, suspension tower, door hinge or engine.

## Work by subsystem

| System | This pass | Further work for close-up realism |
| --- | --- | --- |
| Structure | Rails, sills, roof members, pillars and braces get different responses after permanent shortening. | Author a separate structure for each body type. Model the firewall, floor tunnel, engine cradle, subframes, suspension towers, roof rails, doors and joints with their real mass distribution. Calibrate crush against measured force and travel. |
| Override | Cross-height rail impulses include a vertical component. Tyres test each other at the suspension locations. | Model the actual heights, angles and break loads of bumpers and truck underride guards. Include wheel-to-fender contact, suspension stops and self-contact of folded panels. |
| Mechanics | A locally damaged core mount can move within its bay. Lower-arm shear changes wheel pose and steering. Fluid loss can leave slick patches. | Give the engine, gearbox, radiator and differential their own masses and connections. Simulate tie rods, knuckles, half-shafts, brake lines, hubs, dampers and individual links. Distinguish a seized engine from a running engine with a broken drivetrain. |
| Appearance | Damaged panel edges can separate at prepared seams, with the inner parts visible. Lamp glass breaks, bumper brackets fail and shortened door apertures can jam. | Model inner and outer panels with thickness, welds and seams per vehicle. Add local material failure, torn textures, cab interiors, exposed wiring and hoses. Render wheel-well intrusion and collision-driven debris throughout the crash. |
| Contact | Multiple shell contacts, wheel contacts and limited resistance to separation at a torn seam. | Resolve moving surfaces against other surfaces and against the same vehicle throughout each step. Retain individual contact patches and explicit entangled parts. Test changes of contact topology without energy spikes. |
| Environment | Highway guardrail posts and beams retain lateral bends, collision boxes follow them and adjacent fence panels can weaken. | Add flexible spans and post pullout, breakable joints between spans, vehicle wrapping around trees and narrow poles, movable barrier sections and separate material curves for wood, masonry and concrete. |

## How to verify progress

1. Run matched free and wall-backed tests at 30, 60, 100 and 150 km/h. Capture intrusion, both rear hub heights, time airborne, pitch, peak energy and the motion after the initial impact.
2. Repeat full frontal, offset, narrow pole, side, rollover and wheel-to-wheel impacts with the same starting conditions. Repeat on already damaged vehicles. Vary pitch, braking, load and target mass.
3. Compare high-speed footage against the physics state at identical timestamps. Check the first contact, maximum compression and final position. A low overlap between the sampled shells can still leave visible meshes intersecting for several frames.
4. Record the speed change, acceleration over fixed intervals, crush distance at the bumper and firewall, wheelbase change and occupant-space intrusion. Compare with instrumented crash tests of comparable vehicles before claiming real-world accuracy.
5. Measure the 95th and 99th percentile frame times for one, two, four and eight active vehicles. Keep distant traffic lightweight and retain permanent damage when changing simulation detail. Test network authority and replication separately.

## Reference concepts

BeamNG documents [beam properties](https://documentation.beamng.com/modding/vehicle/sections/beams/), [collision triangles](https://documentation.beamng.com/modding/vehicle/sections/triangles/) and [binding the rendered mesh to structural nodes](https://documentation.beamng.com/modding/vehicle/sections/flexbodies/). These are useful design references. The implementation and calibration in this project are independent.
