# Networking

[Architecture overview](../ARCHITECTURE.md)

## Shared world and headless hosting

Protocol 69 requires matching builds on every machine. A normal game host has 239 guest places. The headless host has 240 guest places and no player avatar. Discovery skips rooms whose beacon reports a full roster. A direct client retries its configured endpoint after a disconnect.

From the game folder, run `build\vibe_server.exe --listen 192.168.1.50:47778` with the host's LAN address. Use the same `VIBE_NET_JOIN` setting below on every client. Stop the server with Ctrl+C or supply a final argument giving the run length in seconds. The server keeps running between groups of players. Session changes live in memory and end with the process.

The headless host loads `assets/world/home.server.level` and the navigation assets. It runs the server simulation at 20 Hz and uses the same world snapshots, acknowledgments and player transport as a game host. It supports the exported sites, roads, NPCs, signals and gates, weather and clock requests, door use, car traffic, and late-join crater, aircraft damage and broken prop records.

The listener builds the commuter routes and beach car park from the same road network as the game. It runs ambulance dispatch, quarry trucks, repair crews, apron traffic and sharks. It schedules ambient flights and sends the actual aircraft transforms. Two harbour boats and their four lines use the game's rigid bodies and buoyancy at 120 Hz. A CPU swell model supplies the water surface. The dedicated flight controller tracks waypoints. A graphical host still supplies the full flight controller, local wave wakes, detailed scene collision and player interactions such as taking over an NPC vehicle.

For a two-machine check use an isolated listener and run `build\vibe_server.exe --exercise 192.168.1.50:47778` on a second PC. Two scripted clients drive, fire and send aircraft poses. The passenger reconnects to check the world state. The test also checks for all four service fleets, ambient aircraft, moving hulls and rope motion. It exits with a nonzero code if any required observation fails.

For a local test start the listener on `127.0.0.1:47778` and run `build\vibe_server.exe --crowd 47778 48 10 dedicated` in another terminal. The test checks each observer for 47 other players, live NPC snapshots and agreement about a nearby person. The ordinary `--crowd` modes count the game host as another player.

### Game host behaviour

- Player positions use the home planet projection on the wire. The receiver transforms them into its current chart for avatars, hit tests, the map and radar. Two signed centimetre residuals preserve motion between distant float coordinates. A full reference player state is 50 bytes. Delta updates omit unchanged fields.
- A zero-minute day freezes the clock. Weather and season changes still travel. A pistol has its own pose bit and fire tag, independent of the passenger slot.
- The host broadcasts the ambient flight seed and complete active flight list, up to 20 flights. Near the harbour it also sends both hull poses, motion and four mooring lines at 10 Hz. Clients keep running their local physics between corrections.
- Late arrivals receive the crater and aircraft data followed by as many ordered reliable prop pages as needed, including bus shelter pieces. Each page stays within 8 KiB.
- While the window has zero size, the session and island simulation continue. A host in another chart also keeps serving players on the island.

### LAN host migration

The host selects the lowest connected guest ID in a discovery room. It sends a checkpoint roughly once a second when the previous transfer has drained. Compression and decompression run on workers. A separate reliable channel carries an initial image followed by changes against the last image. A partial transfer leaves the previous complete image available. The standby also receives distant car poses and damage outside its ordinary view radius.

When the host disconnects, a standby with a complete image received within eight seconds advertises the room, keeps session time and weather, and takes over the simulation. The checkpoint includes pedestrian plans and reservations, commuter journeys, the town, ambulances, quarry trucks and road crews. Aircraft in transit can fly out on their last heading. Remaining clients rediscover the room. Vehicles, craters and broken objects use the replicated state already on the successor.

Changes since the last complete transfer can be lost. Incompatible island data or an early disconnect can leave only the last visible poses. A direct connection always retries its configured endpoint. Hosting with `--listen` keeps the world in one server process.

### Player authority

Both hosts retain short histories of player poses in the planet's home chart. They check walking steps and swept player contacts, send position corrections, and check reported damage against shots, recent target positions or vehicle movement. Receipt-only heartbeats keep a stationary target current. Clients still predict their own motion and determine world intersections. Flights, explicit teleports and respawns have separate movement rules.

## Large multiplayer sessions

In a game-hosted room the host plays and runs the shared world. A room has 240 places including its host. The host must stay in the game. Use the same build and world data on all machines. For a trusted LAN, set one of these environment variables in the PowerShell window that starts each game. Substitute the host computer's LAN IPv4 address. Leave both unset for normal discovery.

On the host, from the project root, run

```powershell
$env:VIBE_NET_LISTEN = '192.168.1.50:47778'
& .\build\vibe.exe
```

On each joining computer, from the project root, run

```powershell
$env:VIBE_NET_JOIN = '192.168.1.50:47778'
& .\build\vibe.exe
```

Use a shared free-roam session. Solo events can delay joining. Direct sessions skip beacons and elections. A direct client takes one ephemeral socket and retries only its configured host. The listener checks the direct handshake and the build's protocol version. Movement and some hit decisions still come from the client. The game has no public matchmaking or account verification. Keep this mode on a trusted network.

Every 100 ms the host captures one world. For 16 or more viewers the frame workers encode independent snapshots in batches of eight. Each viewer keeps a separate budget, history and acknowledgements. ENet sends them on the owning thread after the workers finish. Clients allocate interpolation history by the highest slot used, with a small index for the full key space. A slot change clears both pose history and appearance. NPCs, vehicles and objects outside a viewer's interest area can be absent until they are relevant again.

### Player updates under packet loss

Direct connections use compact player snapshots. In a discovery room each guest offers this format in the ENet connect data. A supporting host responds with a compact snapshot. The guest waits for a successful decode before sending receipts. Either end can use the original protocol 69 format with an older build. The choice is per connection and starts over on a host change.

The host and guest both use the same pose stream. If a player moves away and returns to a previously acknowledged pose before the movement is acknowledged, the sender transmits an explicit record with no changed fields. This restores the original pose even if the other machine saw only the short movement. The sender repeats that record until a receipt covers the return. A repeated timestamp refreshes the player's presence without discarding predicted motion.

The sequence number occupies one byte. Each sender keeps the full packet count locally and uses only acknowledged packets from the current history. After two seconds of silence, a newer self-contained packet restarts the receiver's history and receipt mask even if the sequence wrapped. This covers a gap in player updates while the connection itself remains alive.

Compact snapshots reuse the player slots. A new slot occupant uses the ordinary state delta against a known zero state, so a dropped packet cannot leave the new player using the old occupant's fields. There are 16 slots per packet. See [Player interest and social cues](#player-interest-and-social-cues) for the rotation rule.

Clients using compact snapshots add a two-byte receipt mask to their own player update. The host can distinguish a lost rotation from a missing acknowledgement, even across a sequence wrap. It selects the latest state of the affected players again, keeping the close group and at least half the rotating slots for regular updates. Up to 32 missing players can wait for a retry. A subsequent receipt or departure cancels the queued retry. The host tracks the latest confirmed update for each player on each participating connection. After 1.1 seconds without confirmation it queues a fresh update, then allows 230 ms for a receipt before retrying. This covers loss bursts longer than the receipt mask and missing rotations that overflow the queue. In rooms with at least 16 viewers, an idle area with active entities sends an eight-byte heartbeat after 250 ms, normally on the third world tick.

The bone buffer holds 320 characters per frame. Visible network players are ranked by distance and recent interactions. The first 12 can use the full solver, the next 24 use at most the middle solver, and other visible players use cheaper poses. Close reactions keep priority. Distant players reuse poses for one or two frames on staggered schedules while the root transform continues moving. NPCs retain their own selection of up to 40 nearby animated bodies.

### Reproduce the load test

Build the game and server with `bash tools/dev/bld.sh --tests=transport,interest,server,netint`. From the project root run `bash tools/dev/net_crowd.sh cluster` for the filling station and `bash tools/dev/net_crowd.sh spread` for four districts. Each starts one hidden game through the usual lock. `VIBE_TEST_NET_HOST=0` binds only an ephemeral loopback port for this automated run. `vibe_server --crowd` runs the 200 moving client sessions on the same PC. The script prints the two log paths in `build/trshot`.

The game reports present, visible and drawn players. Each client owns a real ENet connection and a separate replica. Once per second from second five, the runner checks membership, fresh player states, receipt of NPC snapshots and agreement on at least one nearby person's ID, appearance and position within 75 cm per district. It reports invalid snapshots, reconnections and the longest interval between snapshots. A test failure returns a nonzero exit code.

To simulate a worse link in both directions, run `VIBE_NET_LAG=40 VIBE_NET_LOSS=2 bash tools/dev/net_crowd.sh spread` in Git Bash. This delays outgoing messages by 40 ms on each end and drops 2% of unreliable messages. It does not simulate congestion on a shared uplink.

### Dedicated server checks on 2026-12-20

The listener and all simulated clients ran on one PC with `VIBE_NET_LAG=40` and `VIBE_NET_LOSS=2` on both ends. The commands were `vibe_server --listen 127.0.0.1:0` and `vibe_server --crowd <reported port> <clients> <seconds> dedicated`. Each check after the first five seconds required a complete roster, fresh updates for every other player, world snapshots and a common nearby NPC. Neither run had a reconnect or an invalid world snapshot.

| Clients | Duration | Checks passed | World snapshots decoded | Longest world snapshot gap |
| ---: | ---: | ---: | ---: | ---: |
| 200 | 13 s | 9/9 | 22,073 | 400 ms |
| 240 | 18 s | 14/14 | 37,888 | 501 ms |

The two-client `--exercise` check used 35 ms each way and 3% loss. The passenger rejoined and saw the earlier aircraft damage. Both rounds received the driver's vehicle, shot and hit, the four service fleets, flight updates and moving boats and ropes. These short tests cover game traffic over loopback. Physical links and long sessions need separate measurements.

### Measurements on 2026-12-19

One game at 1920 × 1080 with a 0.74 render scale hosted 200 clients for 20 seconds on the same PC. The two runs below used identical checks. Each client had 200 other players including the host. A fresh player has a decoded state and a presence update less than two seconds old.

| Test | Passed samples | Visible players drawn on host | World packets decoded | Longest world packet gap | Median GPU frame |
| --- | ---: | ---: | ---: | ---: | ---: |
| Filling station | 16/16 | 200/200 | 37,218 | 301 ms | 13.35 ms |
| Four districts, 40 ms each way, 2% loss | 16/16 | 50/50 | 29,146 | 734 ms | 12.22 ms |

Neither run recorded a reconnect or an invalid world snapshot. In the filling station run the host sent about 2.5 MB/s of game payload. The player stream alone went from roughly 3.58 MB/s in the first crowded run to 2.28 MB/s with compact names. The largest client interpolation history in either final run was 162 KiB for 384 slots. This excludes the key index and the rest of the client. The previous history allocated all 24,576 keys at startup.

Only the host rendered the scene. The test clients walk and decode world state. Real internet links, extended sessions, concurrent vehicle damage, combat and 200 separate rendering machines still need field tests. Actual upload requirements include transport headers and retransmissions.

## Arriving after a collision

The host runs traffic even when its camera is elsewhere. The machine simulating contact reports the damaged shell, missing parts, windows and settled tilt. The host checks the report against the traffic view, appearance and position. Only the host applies traffic impulses. Live impacts and tilt updates go to nearby witnesses. Each viewer gets the latest damage reliably within 900 m, before the 700 m model pool is needed. The ordinary world snapshots continue to place the car while it slides.

`TrafficDamage` keeps a record per damaged traffic view independent of the model borrowed for drawing. A new model can take the same shape after a trip away. Applying old damage skips the impact sound, glass burst and physics impulse. Fire age includes elapsed session time. The host withdraws records when the car leaves traffic, changes appearance, is picked up for recovery or jumps more than 60 m between world ticks. A disconnect by the driver who caused the collision leaves the traffic record intact.

For player vehicles, entering the area triggers a reliable copy of the last accepted pose and available damage using the original timestamp. A newer live pose takes precedence. Final panel and wheel transforms can be retained outside the 250 m debris physics radius.

Run `bash tools/dev/net_crowd.sh arrival` to strike a traffic car with the game's test hook. Half the clients start in town. Ten seconds into the run they move to the filling station. The test checks that the distant clients receive no early shell and that all clients agree on the same encoded damage and orientation for at least the last three samples. It also runs the usual player and NPC checks. The `[transport]` tests exercise a disconnected striker, late join, streaming the same model again and retiring a wreck.

On 2026-12-19 the arrival run hit a traffic sports car at 95 km/h. At second ten, 100 nearby clients agreed on the shell and none of the 100 clients in town had received it. At second eleven all 200 agreed. Both the local run and the repeat with 40 ms simulated delay each way and 2% unreliable message loss passed all 16 checks. The host rendered the collision. The observers compared replicated data.

## Connection lifetime

The wire version is defined in `src/engine/net/net_state.h`. Use matching builds. The changes from 2026-12-18
keep the packet formats and the existing 16-slot player stream.

The reliable hello assigns a local generation to each player. A new connection
can reuse the same player ID before the previous socket times out. The host
resends the changed world, weather, claimed traffic cars and parked wrecks even
when the player count stays the same. Craters, damaged aircraft and roadside
changes go out on hello. A delayed second damage update covers cars that
were still being created when the first update arrived.

The host discards the departed driver's interpolation, pending shots, ownership
and collision history. It takes over the parked car at its last displayed pose
and retains its damage. Empty cars keep their normal door locks while the
host publishes their pose. A parked update during entry leaves the local
chassis in place. Concurrent driving claims use the lower player ID.
Both local and remote cars use the failed suspension joint to determine which
way a wheel folds. A late repair rebuilds the wheel from the last travel,
steer and roll.

Player visibility expires after two seconds without a heartbeat. The reliable
connection owns the avatar slot until leave or replacement. A returning player
gets a full state in every observer's stream until acknowledged. Fleet and
world deltas also start fresh on reconnect. Solo race events and replay defer
automatic LAN joining until normal free driving resumes.

The road works block has twelve fixed cone positions per team. Only the bits
set in the cone mask identify standing cones. Unused positions are sent as
zeroes and skipped on receipt. This keeps a spare cone slot from discarding
the whole fleet, including both recovery trucks.

Run `bash tools/dev/bld.sh netpulse --tests=netint,transport,hubstrike` to
exercise the stream, vehicle handoff and wheel reconstruction. The
[transport tests](../../tests/test_net_session.cpp) use real ENet sessions
bound to ephemeral loopback ports. No discovery beacons leave the machine.
They include 60 ms of simulated delay in each direction and 8% loss of
unreliable packets. The peers check an unchanged fleet, a fragmented
join block, weather, a full set of dent marks, a detached grille and four
damaged wheel mounts. With `VIBE_LOG_NET=1`, the bandwidth report separates
road works, car clock probes and crash decisions from player traffic.

## Player interest and social cues

The session ceiling is 240 players. A 30 Hz host tick packs each live
state once into `PlayerRoster`. Each connection keeps a `PlayerInterest` cursor.
Up to 16 other players fit directly. For a larger set the receiver keeps priority
slots for fellow passengers, targets and close approaches. The rest cycle in
stable ID order. At capacity at least four slots stay on priority players and up to twelve rotate. A one-slot shift after each sweep reduces sensitivity to periodic
loss. Rotating subjects use the existing bounded velocity predictor. The
four-bit slot number always refers to a local delta dictionary, never an identity.
Vehicle and nearby sound filters reuse the receiver position from this tick.

The NPC view's slow byte 0 uses bit 6 when a free walker or idle bystander
has a social cue instead of an action target. Bytes 7–15 carry resident and
partner IDs, reaction, event, voice line, reputation, group and story. The
clock advances locally between changes. Seats, props, targeted actions, cars
and player-specific greetings retain their normal encoding. Run matching
builds for the same behaviour on every screen.

Run `build/vibe_server.exe assets/world/home.server.level 12 240 mix` from the
repository root to exercise the NPC world, entity replication and player stream
with standing, driving and flying clients. The runner checks presence gaps and
packet sizes. The reported stream time includes simulated receive and ACK.
This is an in-process test. Use `tools/dev/lan_pair.sh` for actual ENet transport.
The load test excludes the renderer, transport overhead and live player input.
The `[interest]` tests inject loss and verify slot reuse and social cues.

On 2026-12-18 a 30-second run with `30 240 mix` completed 300 world ticks.
The host averaged 4,022,921 bytes/s for the player stream and 70,481 bytes/s
for world replication. The largest player packet was 856 bytes. The longest
gap between appearances of a player in a receiver's stream was 0.800 s.
These figures describe the in-process simulation.

## Protocol 62 migration

The fixed agent range has 512 slots. This moves the starting indices of commuter views. Rebuild clients and the server together.

## Multiplayer (LAN)

Each available instance broadcasts a beacon on UDP 47777. Among solo players
the lowest ID hosts on UDP 47778 or the next available game port. When the
host leaves, the others elect again. Each client simulates its own player.
The host and clients check player updates at 30 Hz and send changes or
heartbeats. By default remote movement uses the estimated current session
time with bounded extrapolation and smoothing. Shots, hits and deaths are
reliable events. The shooter checks hits against the avatar as drawn on
their screen (`mp_bolt_hits`).

Other players each have an animator of their own (`MpAvatar::animator`): `mp_pose_avatars` turns
their state into its input (`net::remote_body_input`, since 2026-12-13 - "One drive" below), picks a level of detail
by their size on screen, and writes their bone palette (the GPU skins). No pose data is sent: position,
velocity, the aim and how far its point is, the wish of the keys or the stick, stance, weapon and a shot
counter are packed as changes against an acknowledged state.

**One drive: another player's body moves as his own third-person body does** (2026-12-13, agent "lananim", protocol 56;
`src/engine/body_drive.h`, `net_anim.h`, tests `[lananim]` in `tests/anim/test_body_drive.cpp`;
`docs/animation/architecture.md` "One drive"). The own body had got, in two days, the hips to the travel unless aiming,
the wish from the stick's real push, the player's tuning (walk band, foot-lock release, plant pivot, run stance width) and
the aim point for the bore; the copy other machines draw was still told "hips = view", a wish from four key bits (none at
all from a stick), the rifle carried low at a sprint, and had the default tuning. Now there is one path:
`body_drive::Drive` is what a body is driven by (eye, velocity, the aim from the eye to what the crosshair is on and its
distance, the wish, aiming, sprint / crawl, stance, what is held, the shot counter). The own machine fills it from the
controller (`VulkanEngine::body_drive_local`, tps.cpp), poses its body from it (`body_drive::step` - the hips' turn, was
the body of `tps_body_frame` - and `body_drive::fill`) and sends it (`net::drive_to_state` in `mp_update`); another
machine reads it back (`net::drive_from_state`), eases the velocity and the view's turn over the network's 30 steps a
second (`body_drive::Eased`, 45 / 30 ms), and goes through the same `step` / `stand` / `fill`
(`net::remote_body_input`), with the same tuning on its animator (`body_drive::tune_new`, `tune_frame`).
RULE: a change to how a player's body stands, turns, aims or is tuned is made in `body_drive.h` (or the animator), never
in `player_body.cpp` or `multiplayer.cpp` alone - or the two drift apart again. On the wire (`PlayerState`;
`PackedState` 45 -> 48 bytes): `yaw` / `pitch` are always the AIM (not the hips' yaw, which a third-person sender used
to send), `aim_dist` (a byte: 0.3 m - 1.5 km in 3.4 % steps, 0 = not known), `wish_yaw` (a byte) and `wish_push` (a
byte: the share of the pace asked for - a stick part way), flag `kFlagFaceView` (the sender's setting
`third_person_strafe`). Not replicated, by choice: the hips' yaw itself (each machine runs the rule; after a join or a
respawn a copy that stands still faces the aim until it first moves), MotionBricks on stairs (a copy is on motion
matching), the human pace (`tps_pace`, off by default), a torch in the hand. The animation SET is each machine's own
(LaFAN1 cooked there, or the shipped one): no pose crosses the wire, so two machines need not have the same set.
Shots are stamped events, de-duplicated and played when the delayed picture reaches their moment.
`draw_remote_players` draws body + what they carry through `draw_viewmodel` with their camera
matrix (`mp_draw_`). Whether a player can be hit never depends on whether or how they are drawn.

Off for automated runs (`--frames`, `--screenshot`) unless `VIBE_NET=1`; `VIBE_NO_NET=1` turns it
off entirely. Two instances on one PC work (the second takes the next game port).

Cars are replicated too: see "Cars: drawn between physics steps, and on the network" below.

## Remote cars: where they really are, which car it is, whose sky (2026-12-05)

**Where they really are** (the owner: "lan delay. other player car is far from where it is really"; `net_state.h` `CarBuffer::present`, `ClockOffset::add`; `net.cpp` `Session::interpolate`; tests `[car]` in `tests/anim/test_net.cpp`). Measured with two copies on this PC (`build/trshot` pair, the host drives the course on autopilot at 30 m/s, the client watches; `VIBE_LOG_CAR_TRUTH=1` on both: the sender logs where each car it simulates IS every frame, the receiver where it SHOWS it, both on the PC's steady clock; `perl tools/dev/car_truth.pl <sender.log> <receiver.log> [min m/s]` lines them up):
- *Before*: off by 7.5 m on average (median 8.3, 95 % 11.3, worst 13.9 m) - 263 ms of travel at that speed (median 297, worst 462 ms).
- *Causes*: (1) a car was drawn in the past on purpose, between two states: 100 ms at least (3 m at 30 m/s); (2) that delay was the link's lag + 50 ms, and the lag "rises at once, falls slowly": every late packet - a long frame of the sender or the receiver, a shader being built - pushed it up for many seconds (the shown time ran 250 ms behind the newest state to 430 ms ahead of it in the run); (3) the client's estimate of the host's clock moved half a millisecond a second, so an error from a long frame at the join stayed for minutes.
- *Now*: a car is shown at the session's NOW (`present`): from its newest state on along its velocity and its turn (`sample`: the velocity turned by w x v, the body turned by w) for the time that state took to come, and what a new state corrects of that fades over 0.1 s (`kCarSmoothS`; more than 3 m is taken at once). The time it took is not guessed: when the sender's stamps come in AHEAD of our clock (its clock ahead of ours: `floor_ms` < 0) the car is shown that much later. The clock closes an error over 20 ms at 20 ms a second (2 % faster or slower for a few seconds), smaller ones at half a millisecond a second as before.
- *After*: off by 0.31 m on average (median 0.34, 95 % 0.37, worst 0.41 m) - 10 ms of travel (worst 14 ms), 5577 frames at 20 m/s or more. (The client drew 3 - 30 frames a second in the first run - the PC was busy with the owner's game and shaders being built - and 60 - 140 in the second; the numbers before are not only the long frames: the delay itself was 100 ms at the least.)
- In the unit test (8 - 30 ms on the way, 144 frames a second, a 120 m bend at 30 m/s): 3.0 m behind before, 3 cm after (worst 3.5 cm); every fourth state lost: 4 cm; the sender's clock 80 ms ahead: 0.44 m. A frame's step changes by under 3 cm.
- *The client driving, the host watching* (the same pair, the other way; 2026-12-05 late): off by 0.26 m on average (median 0.31, 95 % 0.34, worst 0.35 m; 9 ms of travel), in a second run 0.42 m (median 0.43, 95 % 0.48; one frame 2.7 m).
- *Players on foot at the present too* (2026-12-05 late; `SnapBuffer::present`, `VIBE_NET_PLAYER_DELAYED=1` as before; the clock and the fading are the cars' - `PresentClock`, `SmoothCorrection` - with 0.08 s and 2 m for a walker, who turns and stops at once; test `[walk]`). Measured with the host sprinting a weaving circle (`VIBE_TEST_WALK=sprint`, 5.4 m/s on average), the client watching, `car_truth.pl <host.log> <client.log> 5` (the player is "car" 900): *before* 0.58 m behind across the ground (88 ms of travel; median 0.59, 95 % 0.69, worst 0.89 m), *after* 0.07 m (11 ms; median 0.08, 95 % 0.12, worst 0.24 m). (The height was 0.36 m off on average in both runs - not steady: 0.3 - 0.6 m below the sender going up a slope, above it going down. The walker's controller keeps its velocity level and sets the body on the ground, so vy = 0 is sent while the height changes up to 5 m a second; carried on and smoothed with vy = 0 (and before, 100 ms in the past) the body lagged in height. `SnapBuffer::add` now gives a grounded state the vertical velocity the last two grounded states' heights say; test `[walk]` "running up a slope": under 3 cm.) In the unit test (a 7 m/s sprint that weaves and stops dead every fifth second): 0.56 m before, 2 cm after, 0.44 m at worst for a moment at the stop. The first run at the present showed the player 155 ms AHEAD: the first snapshot's states were timed by the session clock of before the clock was known (this machine's own start - a minute off), and the least delay seen stood for a minute; `net.cpp` now times them by the clock just learnt, and `PresentClock::arrived` ignores a state two seconds early. A remote shot waits for the moment its shooter is SHOWN at (`Session::take_events`: `RemotePlayer::shown_ms` - the present now; it was the picture of 100 ms and more before), so the flash comes with the raised gun; hits, deaths and leaves pass at once as before. `VIBE_LOG_CAR_TRUTH=1` also logs `[shottruth] TX` (a shot leaves) and `SH` (another copy plays it) on the PC's steady clock.
- `VIBE_NET_CAR_DELAYED=1`: cars drawn as before (to compare); `VIBE_NET_PLAYER_DELAYED=1`: players on foot.

**A car is known by its key (2026-12-05, protocol 36; the owner: "multiplayer. sometimes other player gets different car"; `net_state.h` "A CAR'S KEY", `jeep.cpp` init_jeep / `jeep_net_receive` / `npc_car_make` / `npc_taken_tick`; tests `[carkey]` in `tests/anim/test_net.cpp`).** A car was named on the wire only by its number in `jeep_all_`, a list each machine builds itself. Causes found that make one number two different cars:
- *A car taken from the traffic while the machines were apart* (playing alone before the session met, or the host lost for a moment - the reconnect of 2026-12-03 shows it happens): it got the next number on that machine, the host gave the same number to another car, and `npc_car_make` took the host's record as "told again: we have it". From then on the states of one were drawn on the other: another model and colour.
- *Both sides told a newcomer their list* (`npc_taken_tick`): a client's own cars, numbered while apart, were offered to the host and passed on to the others.
- *A client numbered a car itself* when its copy of the NPC world was not the host's yet (the moment after joining: `npc_take_car` asked `replica()`).
- *The paint was looked up by each machine* (`npc_views_[agent]` for the military police's olive): a late joiner's view of that number is somebody else by then.
- *The start-up list depends on the files and switches* (a missing car folder, `VIBE_NO_HILL_TRACK`, `VIBE_NO_MORE_JEEPS`, another build): every number after the gap is another car.

What it is now:
- *Every car has a key* (`JeepState::net_key`), worked out alike everywhere: a start-up car from its folder, file and paint (`car_key_startup`, a second alike told apart by `car_key_nth`; keys 0x0001 - 0x7FFF, listed in the log: `[jeep] the players' cars' keys`), a taken car from the host's record (`car_key_taken`: number, agent, kind, look, paint; 0x8000 - 0xFFFF). Every car state carries it (`PackedCar` 50 bytes).
- *A receiver looks the car up* (`car_index_for`): the sender's number when that car here has the key, else the car with the key wherever it is, else none - the state is left alone (logged once: `[net] car N of ID (key K) is no car here`), never drawn on another car.
- *The host's list is THE list*: only the host tells a newcomer of the taken cars; a client never numbers a car itself (it asks the host); a record from the host whose number is another taken car here puts the host's car under that number and moves ours to the end of the list - a car of this machine only, whose states nobody draws on another car.
- *The paint travels with the record* (`NpcCarTaken::paint`, `kTakenPolice`, in `Event::b[2]`).
- *Nothing by its number alone* (protocol 37, 2026-12-05 late): a car's damage (`kMsgCarDamage`: the key in two bytes before `car_damage::encode`'s; `Session::send_car_damage(key, ...)`), getting in and out (`Event::CarEntry`: the key in `to`'s high 16 bits), the car a passenger rides in (`PlayerState::ride_key`; the weapon byte's number is a hint) and the host's "who drives it" (`net.cpp` `car_owner`, `car_taken_by_other`: by key; the remote cars' list too, one entry per key) all look the car up with `car_index_for` - no car here with that key: nothing is applied, no dents, door or passenger on another car.

**Multiplayer: whose settings** (the owner: "stars and moon brightness not working in multiplayer"; `net.h` `world_take`, `net_state.h` `host_clock_taken`, `multiplayer.cpp` `mp_sync_world`; test `[settings]`). The rule: the WORLD is the host's - the weather (on, type, amounts, season, how long a change takes, how often it changes) and the clock; the LOOK of the sky is each machine's own - the moon's brightness and phase, the stars, the sun's colour and strength, clouds and fog (`WorldState` has no field for them; `net.h` static_asserts its size). Checked in a pair run: the host at moon 0 / stars 0, the client at moon 1 / stars 2 at 23:30 - the client's log says the moon is in its sky at 1.00 and its picture shows the stars. What was wrong: a client took the host's "day and night" switch with the clock. A host with it off stands at its own fixed sun, which is not sent, so the client stood at ITS fixed sun (by day, as a rule) - and the moon and the stars only come with the running clock (`environment.cpp`, the moon's disc in `lens_fx.cpp`): their sliders did nothing there. Now a client takes the host's clock only while the host has one running, and keeps its own otherwise. Since 2026-12-05 late: *a client's settings file keeps its own world* - what it had when the host's world first came (`MultiplayerState::own`) is put in place while the file is written (`mp_world_swap_own`, from `save_settings`, like the sun's own values; the clock only if the host's was taken), and it comes back when the session ends (logged: `the session is over`). *A client's weather request carries the host's clock* while the host has none running (`net_state.h` `world_request`): a client's choice of weather no longer switched the host's clock on and moved its sun to the client's time. Not changed: two copies on one PC share one settings file and read each other's when it is saved.

Tests: `tests/anim/test_net.cpp` `[car]` (a remote car at 30 m/s within a metre, with loss, with the sender's clock ahead; the clock closes a large error in seconds), `[carkey]` (keys, the lookup), `[settings]` (whose clock, the client's request), `[walk]` (a sprinting player). Hooks: `VIBE_LOG_CAR_TRUTH=1` (both machines: where a car - and a player on foot, as 900 - is and where it is shown, for `tools/dev/car_truth.pl`), `VIBE_NET_CAR_DELAYED=1` / `VIBE_NET_PLAYER_DELAYED=1` (drawn in the past as before), `VIBE_TEST_WALK=sprint`. The pair run of the key: the host drove the third jeep (number 26 there), the client ran with `VIBE_NO_HILL_TRACK=1` (four cars fewer): "[net] car 26 of 00000001 (key 62B3) is number 22 here" - before, number 26 was past the client's list and the car never moved there (and a number inside it would have been drawn on another car).

## The server module: one world for every player (2026-12-03)

The owner: *"fix all lan things. game state including positions of all cars, people, traffic lights should be
send. also think of optimzing. we should not send info that super far away? we dont have server logic. maybe
include server logic in the client anyway. so later we can move this to a backend."*

**What was wrong (the audit, protocol 25, two instances on one machine, `VIBE_LOG_NET=1`).** The host sent
the whole NPC world as one block four times a second - and since the commuters that block is about 14 kB
while the session's largest packet was 6.5 kB: `send_npc` dropped it without a word. A client never became
a replica: it ran **its own** NPC world from the same seed, a little out of step (car 23: host (1540, 1326),
client (1507, 1378) at the same session time). The lights, the booms, the sharks and the flares were
stepped by each machine for itself (host's lights `2 2 1`, client's `0 0 2`). Craters were dug only by a
machine whose eye was within 380 m of the blast. A client that lost the host for a moment while both loaded
could end up joined but nameless on the host for ever (the host showed no second player).

| System | Before (protocol 25) | Now (protocol 26) |
|---|---|---|
| Players: pose, weapon, shots, hits, deaths | same (states 20/s, events reliable) | unchanged |
| Players' cars, their damage and dents, aircraft flown | same (`kMsgCar`, `kMsgCarDamage`, `kMsgPlane`) | unchanged |
| NPC world: people, traffic, commuters, police, buses | **each machine its own copy** (the block never left) | the host's: per-client packets by distance, shown between two states |
| Traffic lights | **each machine its own** | the host's (class Light: phase + stage, sent on change) |
| Gates' booms, the airbase scanner | **each machine its own** | the host's (class Gate: state + the check's time; the boom moves locally by the same rule) |
| Flares before a held scene | host only (a client saw none) | the host's (class Flare) |
| Sharks | **each machine its own**, hunting only its own player | the host's, hunting every player; a bite on another player goes to him as a hit |
| Ambulances, quarry lorries | same (own blocks, 4/s) | unchanged |
| Aircraft that taxi | same (own block, 10/s to all) | 10/s within 2.5 km of one, 1/s beyond |
| Weather, season, time of day, wind | same (`WorldState`, 1/s reliable + on change) | unchanged |
| Craters | only on machines near the blast; a late joiner had none | `Event::Crater` + the list to a late joiner; dug when the eye comes within 340 m |
| Rocket launch | same (`Event::Rocket`) | unchanged |
| Security incidents, police dispatch | host decides; the police cars are NPC views | unchanged (the cars arrive with the NPC world now) |
| Field jets in the sky, the air defence, tracer fire | per machine | **per machine** (see what is left) |
| Broken glass, blood, bullet holes, bodies lying (ragdolls) | per machine, from the same shots | **per machine**; a late joiner sees whole glass |

**The module (`src/server/`, library `vibe_server_core`: links `vibe_core` alone - no engine, Vulkan,
sound or socket header anywhere in the folder).**

- `server.h` `server::Server`: the one place the world is decided. It owns the one space of all vehicles
  (`npc::VehicleSpace`), the traffic centre and its lights, the booms, the security centre, the sharks; it
  steps the NPC world, the ambulances and the lorries handed to it (`attach`). IN: `set_players`,
  `set_cars`, `set_obstacles`, `set_time_of_day`, `report`. STEP: `step(dt)` (or its parts). OUT:
  `entities()`, `world()`, `take_bites()`, `take_log()`.
- `world.h` `server::World`: the state the presentation reads and never decides (which light is green, how
  far up a boom is, where the flares burn, where the sharks swim). The server writes it; on a client
  `server::show()` fills it from what was told. The game draws from it either way.
- `replication.h`: `Ent` (an entity: class, id, where it is, a fast part - place, heading, speed, two
  bytes - and a slow part of up to 16 bytes), `ClientRep` (the server's side, one per client), `Replica`
  (the client's side). `views.h`: what each class puts on the wire and how it comes back. `wire.h`: bytes.
- `tools/server/server_main.cpp` -> `build/vibe_server.exe [seconds] [clients] [realtime]`: the module in
  a process with no window. It runs a small built-in world (ring road, a station, a junction, a gate) with
  pretended clients and prints what each is told and the bytes a second.

**Who runs what.** A machine alone and the host: the game's `server::Server` (`vk_engine/net/server_world.cpp`
`srv()`) decides; the same process draws from `srv_world()` - no packets. A client steps none of it:
`npc_tick`'s client branch takes the packets into the `Replica`, calls `npc::World::show` with the views as
they are shown now and `server::show` for the rest. If the host leaves, the client that takes over starts
its NPC world anew (as before) and goes on stepping the lights and booms from where they were.

**Wire format (`kMsgSnapshot`, unreliable; one packet at most 1200 bytes, ten a second per client) - AS IT WAS until protocol 56; since 2026-12-13 (protocol 57) bits, slots, the client's own cell and motions: "LAN: what each player is told" below.**
`u16 seq, u32 time (ms, the session's clock), u8 n_forget, n x u16 key`, then entities until the end:
`u16 key` (class << 12 | id), `u8 flags` (bits 0-1 what follows: fast / slow / both; bits 2-3 the band; 16
cut - do not blend from the last state; 32 rolls; 64 sub-kind), the fast part (15 bytes: place 3 x 24 bits
in cm, heading 16 bits, speed 16 bits in cm/s, 2 class bytes), the slow part (`u8 n, u8 tick, n bytes`).
The client answers each packet with `kMsgSnapshotAck` (6 bytes: the newest seq and a mask of the 32
before it). The server keeps, per client and entity, what that client HAS (acknowledged) - so what stands
is told once, a lost packet is told again after 300 ms, and nothing is told twice for nothing.

**Relevance (`replication.cpp` `rule()`).** Per class three bands by distance from that client, entered at
the radius and left 12 % beyond it:

| Class | near | mid | far | beyond |
|---|---|---|---|---|
| a person | 50 m, 10/s | 120 m, 3/s | 260 m, 1/s | forgotten |
| a car | 120 m, 10/s | 350 m, 4/s | 900 m, 1/s | forgotten |
| a light | 1000 m, on change | | | forgotten |
| a boom | 800 m, on change | | | forgotten |
| a shark | 100 m, 10/s | 250 m, 4/s | 350 m, 2/s | forgotten |
| a flare | 500 m, on change | | | forgotten |

Only what moved is sent again. What is due is sorted by how overdue it is, weighted by band; what does not
fit the packet waits for the next (nobody starves: the wait is the priority).

**The client's picture (`Replica`).** Every entity is shown in the past by its own delay - the interval of
its band + 150 ms (250 ms when near) - between two states that have arrived: no teleports, no
extrapolated ghosts. Cars and sharks follow a Hermite curve through place and velocity; people a straight
line. A change that is no movement (sat down, got in, an act began) carries the `cut` flag: no blend across
it. Up to 300 ms without news a rolling entity carries on by its speed, then it stands.

**Bandwidth.** Before (protocol 25, the junction by the tower, one client): the host sent 8 - 10 kB/s - players, cars, fleets, the aircraft that taxi - and NOT the NPC world (the block never left; had it left: 14 kB x 4 = 56 kB/s to every client wherever he stood). Now the NPC world, lights, booms and sharks cost what is near the client: `vibe_server 30 3` (67 agents, a station): the client at the station 2.1 kB/s, one 150 m out 1.0 kB/s, one 300 m out 0.5 kB/s; the unit test's station 2.4 kB/s; in the game at the junction (334 entities in the world, 103 in the client's range) the first second after joining 7.2 kB/s in 8 packets (everything is new), then only what moves. The hard top is 12 kB/s a client (ten packets of 1200 bytes). NOT MEASURED YET in the game: the steady numbers at the station, on the highway and at the airfield (2026-12-03: the two-instance runs were closed by other sessions' builds before they had run a minute; `build/trshot/lan_pair.sh` and the `repl` line give them).

**Late join.** The NPC world, lights, booms, sharks, flares: the first packets (everything in range is
"not yet known" to a new client, so it is told first). Weather and time: `WorldState` (as before). Players'
cars and their damage: as before. Craters: `kMsgJoin` (reliable, to the newcomer).

**Moving it to a backend.** (1) The process: `vibe_server` already steps the module with no window; give
it the session's socket (today `net::Session` is the game's - the transport belongs in a `vibe_net`
library both link) and treat every player as a client (`ClientRep` per connection). (2) The level: where
the road runs, the station's nodes, the commuters' routes, the lights and booms are put together by the
engine at start-up (`npc_world.cpp`, `signals.cpp`, `gates.cpp`, from `engine/highway.h` and the places) -
that set-up must read from files `vibe_core` can load alone. (3) The inputs that are still the host
process's: bodies lying and crashes heard (the crowd), holes as hazards, players' cars' outlines - they
come from the host's physics; a backend gets them as client reports. (4) What is still stepped by engine
glue on the host and only wrapped: the NPC world's own step (`npc_tick`), the ambulances and lorries
(`medic_tick`, `quarry_tick`: test hooks between the steps), the security centre (`security_tick`: its
flares need the engine's ground), the aircraft that taxi (`taxi_world.cpp`: tied to the flight code),
weather and the clock (`environment.cpp`, sent by `mp_sync_world`). `Server::step()` does all of the
first three in one call (tests, `vibe_server`); the game calls `step_gates` / `step_lights` at their
place in its frame.

**What is left per machine** (and why; round 2 below took the shark shot, the fleets' rates and the jukebox out of this list): the field jets and the air defence (their own engine-side
simulation with drawing in it - they need the same cut as the taxiing aircraft got); broken glass, bullet
holes, blood, ragdolls (made on each machine from the same shots - a late joiner misses them); a shark
shot by a client is hurt only in that client's picture (no event to the host yet); a client's own
ambulance/lorry blocks are not yet in the entity packets (their own 4/s blocks to everybody); a host that
is in another part of the planet does not step home's NPC world, so a client at home sees it stand.

**Files.** `src/server/*`, `src/engine/vk_engine/server_world.{h,cpp}` (the game's side), `net_audit.cpp`
(`VIBE_LOG_NET`), `src/engine/net/net.{h,cpp}` (`send_snapshot`, `take_snapshot_ack`, `send_join_state`,
`session_ms`), `tests/test_server.cpp` (`[net]`, `[server]`), `tools/server/server_main.cpp`.

**Hooks.** `VIBE_LOG_NET=1`: once a second `[netaudit]` lines - bytes and packets a second, the
replication's counts (`repl`), and what this machine shows of every shared system, stamped with the
session's clock: lay a host's and a client's log side by side. `VIBE_NET_LAG=<ms>` /
`VIBE_NET_LOSS=<percent>`: a bad link (what this machine sends leaves late / is lost when unreliable).
`build/trshot/lan_pair.sh <name> <frames>`: a host and a client on this machine, a picture and a log each.

### Round 2 (2026-12-03, protocols 27 to 29): seen with two instances, more in the server module, the level in a file

The first round could not run a host and a client side by side (the machine was full). This round did, with
`build/trshot/lan_pair.sh` (it holds the run lock; both take their picture at the same moment of the
session's clock - `VIBE_SHOT_AT_MS`). Pictures and logs are in `build/trshot/` under the names given.

| System | Whose | Verified with two instances | How (names in `build/trshot/`) |
|---|---|---|---|
| NPC cars at a junction, the car park's queue | the host's | **yes** | `lan_jn_h.png` / `lan_jn_c.png`: the same six cars at the same places, the same walker |
| Traffic lights | the host's | **yes** | `lan_jn_?.log`: `lights 3: 0 0 2` on both at the same second |
| Gates' booms | the host's | **yes** (state by log; the car park's boom in the picture) | `lan_jn_?.log` `gates 7:` - a boom the client is 1.4 km from is not told, as meant |
| Station people, parked cars | the host's | **yes** | `lan_st_h.png` / `lan_st_c.png`, `views` lines (#31 parked at (1585.3, 1236.4) on both) |
| Highway traffic, commuters | the host's | **yes** | `lan_st_?.log` `views`: car 26 at 22.0 m/s on both, the client's about a second behind (a car far off is shown 1.15 s in the past) |
| Aircraft that taxi | the host's | **yes** | `lan_af_h.png` / `lan_af_c.png`: the same jet on the taxiway; logs `taxi 3: 2 (1190.1, -449.9)` and `(1194.2, -450.0)` 0.6 s later; the scanner's boom falling on both (`4/0.99`, `4/0.76`) |
| Sharks | the host's | **yes** (by log) | `lan_jn_?.log`: `sharks 5: #1 mood 2 (2137.7, 14.5, 3931.1)` on both |
| Weather, season, time of day | the host's | **yes** (by log) | `sky hour 8.301` / `8.296`, the same nine weather numbers; a client corrects its clock only beyond 0.01 h |
| The diner's jukebox (new) | everybody's | **yes** (by log) | `lan_st_?.log`: the host's skips arrive (`set to the session's: record 2 at 0.0 s`), both say "Coast Highway Twist at 6 s" in the same second |
| A bomb's crater, late join | the digger's + the list | **yes** | `lan_bm_h.png` / `lan_bm_c.png`: the client joined 22 s after the bomb (`joined late: 1 craters of this session told`) and shows the hole in the road, the bus at it and the queue behind it as the host does |
| Flares, police at a scene | the host's | **yes** | `lan_f2_h.png` / `lan_f2_c.png` (170 s in; the client joined after the bomb): the hole, the queue, the lorry turning back, the police car's light bar flashing beyond the hole on both; logs: host `2 held; flares 4`, client `flares 4` |
| 100 ms lag + 5 % loss | | **yes** | the `lan_bm` pair ran with `VIBE_NET_LAG=100 VIBE_NET_LOSS=5` on both: the same picture; cars one in the other: 0 on both; a car that jumps on the client: 6 in 54 s, 3 - 6 m, all 700 - 900 m from the eye (before this round's fixes: 138 in 115 s, up to 60 m) |
| Reconnect with the same id | | **partly** | `lan_rc_h.log`, `lan_rc_c1.log`, `lan_rc_c.log`: a client killed without goodbye is dropped by the host after 8 s; it comes back with the same id 20 s later, joins, and knows the 119 entities the host tells it. Coming back BEFORE the host noticed (the case the fix in `net.cpp` is for) could not be made: a restart takes 20 s |
| Ambulances, lorries | the host's (own blocks) | by log only | `fleets` lines: ambulance 0 at (1831.1, 3908.5) on both |
| A shark shot by a client (new) | the host applies it | no | coded (`Event::SharkHit`), no run |
| Ragdolls | the start is shared (`NpcHit`: where, which way, how fast), the fall is each machine's physics | no | |
| Broken glass, bullet holes, blood | per machine | - | |
| Field jets, air defence | per machine | - | |

**What changed.**
- **Protocol 27.** A light and a boom are numbered from their NAME (`server/world.h name_id`: 12 bits of a
  hash of "tower", "the car park, in" ...), not from the order they were set up in. `Server::step_npc`
  steps the NPC world (the engine calls it instead of `npc::World::update`), `step_medic` / `step_quarry` /
  `step_taxi` the ambulances, the lorries and the aircraft that taxi - the engine's ticks keep only their
  test hooks, their drawing and the sending. `Event::SharkHit`: a client's shot at a shark goes to the host.
- **Protocol 28.** The diner's jukebox is one for everybody: what plays is "record r began at moment T of
  the session's clock" (`Event::Juke`; the one who presses Use tells, the host repeats it every 8 s). Every
  machine finds the place in the record from the records' lengths (`station_music.h spot_at`,
  `RecordPlayer::seek`), looks once a second and sets its player when it is off by more than 0.75 s.
- **Protocol 29.** A car's style flags go whole on the wire. They were sent in the five bits a person's
  style has beside its act, and a car's flags go up to 64: the ambulance flag (32) and a police car's
  flashing light bar at a scene (64) never reached a client.
- **Bytes.** The host's players packet was sixty a second with every player in it, the receiver included:
  5.7 kB/s to the one client of a two-player game - more than everything else together. Now thirty a
  second (the rate the clients' own states arrive at) and without the receiver's own state: 1.5 kB/s.
  Ambulances, lorries, taxiing aircraft: every block (4/s, 10/s) only to a client who can see one of them
  (600 m; aircraft 800 m), once a second within 3.5 x that, every four seconds beyond.
  Host to ONE client, bytes a second, steady (`net` and `sent B/s by kind` lines):

  | where the client stands | before this round | now | of which |
  |---|---|---|---|
  | the junction by the tower (`lan_jn`, `lan_rc`) | 10 900 | 6 400 before the last step (parked ambulances beside it: 2 500 of the same bytes - now told three times, then every 2 s) | players 1 500, snapshots 1 500, lorries 770 |
  | the service station (`lan_st`) | 8 500 | 3 300 | players 1 500, snapshots 1 400, lorries 190, aircraft 100, weather 100 |
  | the airfield (`lan_af`) | - | 3 800 | players 1 500, aircraft that taxi 1 000, snapshots 1 000, lorries 190 |

  A client sends 1 400 B/s (its own state thirty times a second, the acknowledgements).
- **`VIBE_LOG_NET` says more:** `sent B/s by kind:` (players, cars, snapshots, ambulances ...) and
  `picture:` - cars that jumped (further in a frame than 3 x speed x dt + 1.5 m) and pairs of cars of which
  one drives with their middles within 1.5 m, counted on a host and a client alike.
- **Cars that jumped on a client** (found by that `picture:` line: a client had one to three jumps a second,
  2 - 60 m, the host none). Three causes in `replication.cpp`, all at a change of band: (1) a car that came
  from the far band into the middle one has a second between its two states - taken for "it stood", it was
  held and then put 20 m on (now the longer of the two bands' intervals counts); (2) four states kept per
  entity were too few while its delay shrank from 1.15 s to 0.4 s (now eight, and the delay gives way at
  once if the moment shown is older than the oldest state); (3) a car that went into a band told LESS often
  was shown as before until the next telling a second later - it stood, then was put on (now the server
  tells its state at once when its band gets slower, and the client lets it carry on until its delay has
  grown). A far car whose telling was lost carries on for 0.8 s instead of 0.3 s. Test: "a car that drives
  past through every band never jumps on the client and never stands". After: no jump in 50 s at the
  station; with 100 ms lag and 5 % loss 6 small ones in 54 s, all beyond 700 m.
- **Hooks of this round.** `VIBE_SHOT_AT_MS=<ms>` (the picture at that moment of the session's clock, the
  run ends after it), `VIBE_DUMP_LEVEL=<path>` (below), `build/trshot/lan_pair.sh <name> <shot ms> [VAR=val |
  H:VAR=val | C:VAR=val | C+<s> | R<s>]` (a host and a client; `C+`: the client that much later; `R`: the
  client is killed that long after it joined and comes again). A test bomb away from home's grid writes its
  hole into `cache/regions`: give both `VIBE_REGION_DIR=<a scratch folder>`. Other sessions' build scripts
  close every running copy: the pair runs with `VIBE_TEST_NO_CLOSE=1`.

**The level in a file (`server/level.h`, `assets/world/home.server.level`).** The engine cannot be linked
into a server; so it writes down what its set-up made - `VIBE_DUMP_LEVEL=<path>`: the coast road's course
(a point every 2.5 m), every site's nav file with its origin (the station, the pavilion, the pad, the
gate's guards, the airfield, the quarry, the quarter), the soldiers' run, the junction with its approaches,
the lights' heads, the seven booms. `build/vibe_server.exe assets/world/home.server.level 60 3` runs THAT
world with no window: 222 agents (the
station's, the sites', the highway's traffic), 3 lights, 7 booms, four pretended clients at the station, the
pavilion, the pad and the gate, each told 85 - 100 entities in 0.7 - 2 kB/s; the world is sane after 400 steps.
Write the file again when a road, a site, a light or a gate moved (it is a picture of the set-up, not its
source). What still blocks the real world in the server, each with what it needs:
- the commuters' lanes and homes (`npc_world.cpp commute_setup`, 230 lines over `engine/highway.h` lines)
  - into the file as lanes, or `highway.cpp` + `terrain.cpp` moved to `vibe_core` (they include no engine
  header but are fed by the engine's start-up: sites, the water level, the height map's parameters);
- the open land for the hikers (`npc_set_ground`: the terrain's height function);
- the ambulances', the lorries' and the taxiing aircraft's ways (`medic_world.cpp`, `quarry.cpp`,
  `taxi_world.cpp` build them from the hospital's file, the quarry's constants, the airfield's net);
- the security centre's road graph and its flares' ground (`security_world.cpp`);
- what people hear (`set_hearing`: the sound environment's probe) and the bodies and wrecks the host's
  physics reports;
- the transport: `net::Session` is the game's; `vibe_server` has no socket yet.

**Seen and not this module's.** In `lan_f2` one vehicle in the junction is a box lorry on the host and a
white car on the client, at the same place. What a car looks like goes over as one byte (`look`); which
MODEL is lent to it is each machine's own pool (`jeep.cpp npc_cars_place`: "a free car, of the kind its
look asks for if there is one" - else the first free one). A pool that has none of that kind free shows
another kind; two machines whose pools are filled differently then differ. Not looked into further.

**Still per machine, and why.** Broken glass, bullet holes, blood (made from the same shots on every
machine; a late joiner misses them - glass needs a list in the join state, `glass.cpp` was another
agent's this round); a ragdoll's fall; the field jets and the air defence (their simulation and drawing
are one piece of engine code); ambulances and lorries are still their own blocks, not entities of the
per-client packets (their replicas take a whole fleet's block; now by distance).

## LAN: what each player is told (2026-12-13, agent "netint"; protocol 57 - and 60: "The second round" at its end)

The owner: *"for lan we need to have npcs and cars shared as well. we need to compress that information as best as
possible. so other players don't get all information of everything sent. otherwise data becomes too big. think of
something smart here. certain distance only. server lan must process per player. of course the AI npc world must do
the whole world. give life to everyone."*

**What there was (protocol 26 .. 56, "The server module" above).** The host already decided the whole world and made
each client its own packets by distance (three bands a class, forgotten beyond), acknowledged, under 1200 bytes a
packet. But: a record was 18 bytes (a key of 16 bits, a place in whole centimetres of the world, 15 bytes of "fast
part" whatever had changed in it) and everything that moved was told again at its band's rate - ten, four, one a
second - whether or not the client could have worked it out; a client saw the world 250 ms (near) to 1150 ms (far) in
the past; the radii were the same on the ground and in the air; the fleets (ambulances, lorries, road works, the
aircraft that taxi) went as whole blocks of 200 - 600 bytes up to four times a second; the players' cars' states
went from the host to everybody wherever they stood.

**Who simulates what (unchanged, checked).** The host decides the whole world, for everybody: the brain's levels of
simulation and the one space of all vehicles are fed EVERY player's place and view (`npc_world.cpp`: `set_eyes`,
`set_eye_dirs`, `vspace_tick` - the host's own and each client's), so there is full life round every client; the
ambulances, lorries and road works run the whole world whoever is near. What is per client is only what is SENT.

**The design as built.**

1. **Per client, who counts as near** (`server/replication.h` `Viewer`, `seen_dist`). The host gives the replication
   each client's place, velocity, view direction, the point his crosshair is on (from his own state: aim + aim
   distance) and how far he sees (`see_of_height`: 1 on the ground to 3 at 400 m over it - `npc_world.cpp` asks the
   ground under him). An entity's distance for the bands is the least of: as it is now, as it will be in 1.5 s by his
   velocity, as it will be in 1.5 s by its own; halved for a car with its siren on; 5 m when his crosshair is on it;
   divided by `see` (what moves only - a light or a door is told as far as it is drawn); 1.3 times when it is behind
   his back and further than 40 m - but never forgotten for being behind him. The bands (near / mid / far, per class:
   `rule()`, unchanged radii, left 12 % beyond) now say how often something MAY be told; beyond the last it is
   forgotten (the client drops it) and told anew, in full, when it comes back.
2. **Only what the client cannot work out.** The client carries every entity on by its MOTION (`predict`): along its
   heading at its speed, round the arc of its turn rate, up its slope. The server does the same sum with what that
   client was last told and tells the entity again only when the result is wrong by more than a tolerance that grows
   with distance (`tol_of`: 6 cm beside him, 2.5 mm a metre, 6 m at most; the heading 3 degrees for what rolls, 6 for
   somebody on foot), or it stopped / pulled away, or its class's bytes changed. A car on a steady stretch, a walker on
   a straight line, everything that stands: nothing at all. (The motion is MEASURED from one step of the world to the
   next - `views.cpp` `views_to_ents`: a car's turn rate and slope, and its pace as it is really shown, eased: the
   world's `View::speed` is the simulation's and was 1 m/s off what the shown car does.) This is the "walkers on
   paths as chainage" idea without a table of paths on the client: the arc and the slope ARE the stretch of road the
   car is on, and what a bend changes is told when it changes. A commuter at the far level of simulation, which the
   world puts on along its lane 26 m at a go every twelfth step and lets stand in between, is told as an EVEN car
   (from where the last leap put it, on at the simulation's speed): a client sees it drive, where the host's own
   picture has it leap.
3. **Bits** (`server/bits.h`). An entity is named in full once (class and number, 16 bits) and is a SLOT of that
   client from then on - the lowest free one, so a slot is as many bits as his highest slot needs (7 - 8 at a busy
   place). A slot is his until he acknowledged forgetting it.
4. **Places in the client's own cell.** The packet carries the client's cell (64 m in x and z, 16 m in y); a place is
   relative to it at 2 cm (17 + 15 + 17 bits, reaching 1310 m round the cell), 8 cm (15 + 13 + 15) or 32 cm
   (13 + 11 + 13) - the coarsest that keeps the error under a quarter of the entity's tolerance. A client who sees
   far gets the same bits with every unit doubled once, twice or three times (`shift`). A place that does not fit
   goes as whole centimetres of the world (72 bits).
5. **Only the fields that changed against what he ACKNOWLEDGED.** Of the motion the place always goes; heading
   (12 / 10 / 8 bits), speed (13 bits, 2 cm/s), turn (8 bits, 0.01 rad/s), slope (7 bits, 0.5 %) and the two class
   bytes go only when they differ from what the client has acknowledged or an unacknowledged packet carried them. The
   slow part (16 bytes of a view) goes as a mask and the bytes that changed. Nothing is a difference to an earlier
   packet (a place is a place), so a lost packet delays and never breaks; a packet that arrives after a newer one is
   not taken in and NOT acknowledged (it was, until now - the server then believed the client had it).
6. **A rate per client** (`ClientRep::set_budget`, 64 kbit/s unless `VIBE_NET_KBIT=<n>`): bytes saved up at that
   rate, a packet's worth (1200) at most. What is due is sorted by class weight x how overdue x how wrong (new and
   changed-slow-part first); what does not fit waits and its priority grows - nobody starves (test: 600 cars that are
   all wrong all the time at 2 kB/s - everybody known, the near ones under 1 m off, the far under 15 m).
7. **The client's picture** (`Replica`). Every entity is shown 150 ms in the past (it was 250 - 1150), carried on from
   its newest state; what a new state corrects fades in over 200 ms (from its own time, or from when it arrived if
   late) - no jump, and no standing still between tellings however far apart. A flagged change that is no movement
   and anything over 8 m is never blended across. With no word from the server for 1.2 s nothing is carried on any
   further; the server sends a beat (8 bytes) when it has had nothing to say for 0.4 s.
8. **The fleets' blocks** (`engine/net/block_delta.h`): the ambulances', lorries', road works' and taxiing aircraft's
   blocks go reliably, as the runs of bytes that changed against the block THAT client got last.
9. **The players' cars** (`engine/net/car_interest.h`): the host passes a car's state on per client - every state
   within 400 m of him, ten a second to 1.2 km, two to 3 km, one in two seconds beyond; a car that stands as it stood
   three times and then every five seconds; a jump or a change of driver at once.
10. **Events.** An armed NPC's shot (`Event::NpcFire`: tracer, flash, bang - its hit is an `Event::Hit` of its own)
   goes only to clients within 1.5 km of it. Everything else is state and goes to everybody as before.
11. **Another version on the network** is refused in words: the beacon of a game that speaks another protocol is not
   joined (as before) and the log says once `[net] a game of another version is on the network (... protocol 56,
   this one 57): refused`.

**Wire format, `kMsgSnapshot` (unreliable; bits, lowest first; the last byte filled with zeros).**

```
head      seq 16 | time 32 (ms, the session's clock: the world's step the entities are as of) | n_forget 6 | n_records 10
          - a BEAT ends here (8 bytes) -
          cell x 16 (signed, 64 m) | cell z 16 | cell y 12 (signed, 16 m) | shift 2 | slot_bits 4
forget    n_forget x slot
record    slot | named 1 [ key 16 (class << 12 | id) | sub 1 | rolls 1 ] | motion 1 | slow 1
  motion  cut 1 | whole 1 | prec 2
          place: whole ? 3 x 24 (signed cm of the world: x y z)
                       : x (17 - 2 prec) | y (15 - 2 prec) | z (17 - 2 prec)   signed, unit 2 cm << (2 prec + shift), from the cell
          mask 7 (6 until protocol 57): heading, speed, turn, slope, class byte 0, class byte 1, acceleration - then those that are set:
          heading (12 - 2 prec bits round the circle) | speed 13 (signed, 2 cm/s) | turn 8 (signed, 0.01 rad/s)
          | slope 7 (signed, 0.005) | byte 8 | byte 8 | acceleration 8 (signed, 0.1 m/s2; protocol 60)
  slow    full 1 | n 5 | tick 8 | full ? n bytes : mask n, the bytes whose bit is set
```

The client answers every packet that had something in it with `kMsgSnapshotAck` (6 bytes: the newest seq taken in
and a mask of the 32 before it). The fleets (`kMsgMedic`, `kMsgQuarry`, `kMsgWorks`, `kMsgTaxi`, reliable):
`u8 0, the block` or `u8 1, u16 size, runs of (skip, count, count bytes)` with 7-bit numbers.

**Measured.**

*In the game* (two instances on one PC, `tools/dev/lan_pair.sh`, host and client standing at the service station, the
game's whole world - 640 - 663 entities, 135 - 160 of them told to the client; `VIBE_LOG_NET=1`, the host's bytes by
kind; before = protocol 56, commit 3b484b59). The before run's host stood in the background behind the client's
window and ran at a quarter of the clock, so its numbers are per second of the GAME (what the world did in that
second is the same); the after run's host ran on the clock (both copies with `VIBE_TEST_HIDE=1`).

| host -> one client, B/s | before | after |
|---|---|---|
| the world's packets (`kMsgSnapshot`) | 4292 | 773 |
| the fleets: road works + ambulances + lorries + taxiing | 862 + 493 + 440 + 208 = 2003 | 6 + 5 + 124 + 18 = 153 |
| the world, together | 6295 | **926** |
| players' states (untouched: 30 a second) | 1041 (1856 on the clock) | 1856 |
| weather and clock, events | 99 | 103 |

The after run is from BEFORE the leaping far commuters were made even (`views.cpp`, the last change): they were told
as "stands" and "goes" by turns (1201 of its 7863 motions) and at their band's rate (most of the 4250 "place" ones);
that should come off the 773 B/s - not measured in the game again (the six paired runs were used). The players' cars
did not move in these runs (nobody drove): `car_interest.h` is covered by its unit test only.

*In `vibe_server assets/world/home.server.level 120 <n> mix`* (the game's level without its commuters, 343 agents,
plus 160 cars on the 12 km course at 20 - 30 m/s whose pace swells and ebbs; pretended clients, no sockets, no loss;
one stands at a busy place, one drives the course at 28 m/s, one flies a 1.5 km circle 300 m up; B/s after the
first five seconds, in brackets the join's five seconds):

| client | before | after | told (before -> after) |
|---|---|---|---|
| stands at the service station | 2415 (12.3 kB) | 516 (5.6 kB) | 100 -> 101 |
| drives the highway | 1578 (8.6 kB) | 376 (3.0 kB) | 30 -> 31 |
| flies | 224 (3.8 kB) | 463 (4.8 kB) | 10 -> 104 (he sees three times as far now) |
| 2 clients, all of the host's | 3993 | 892 | |
| 8 clients, all of the host's | 13853 | 3622 | |

What a client is shown against where the thing is NOW (people and cars within 150 m): standing 2.42 m off on average
before, 0.59 m after; driving 11.9 m before, 3.45 m after (it is the delay: 250 - 1150 ms then, 150 ms now).

*The host's cost.* Making one client's packet: 6.5 - 8.6 us before, 7 - 10 us after in `vibe_server` (500 entities);
33 - 44 us in the game (663 entities, 160 told; before: not measured there). 8 clients: 36.5 us -> 70 us a tick, ten
ticks a second - 0.7 ms of a second.

**If the host is slow.** A host under 15 frames a second runs its world slower than the clock (the frame's time is
capped) and `Server::stamp_ms` begins its count again every few steps: a client then carries things on too far and is
corrected - seen in the paired runs whose host stood in the background at 3 - 4 frames a second. Hide both copies
(`VIBE_TEST_HIDE=1`) for a measurement.


**Files.** `src/server/replication.{h,cpp}` (rewritten), `bits.h` (new), `views.{h,cpp}` (the measured motion),
`src/engine/net/car_interest.h`, `block_delta.h` (new), `net.cpp` (per-client car states, fleets, the near-only
event, the version notice), `net_state.h` (57), `vk_engine/net/server_world.cpp` + `npc_world.cpp` (the viewers, the
rate hook, the audit's counts), `tools/server/server_main.cpp` (`mix`), `tests/test_netint.cpp` (`[netint]`, 11
cases), `tests/test_server.cpp` (adapted).

**Hooks.** `VIBE_NET_KBIT=<n>`: each client's rate for the world's packets. `VIBE_LOG_NET=1` (as before) now also
says per client how many records went, why each motion went (new, place, heading, stop-go, cut, again; people /
cars) and what a client's packet cost to make. `vibe_server <level> <secs> <clients> mix`: the measuring harness
(`VIBE_SERVER_NO_TRAFFIC=1`: without its own highway traffic; `VIBE_SERVER_TRACE=<view>`: one view's motion every step).

**Not done (as of the first round - (c), (f), (g) and part of (h) were done in the second, below).** (a) No table of paths: a car is carried on by arc and slope, not by "road id + chainage" - the clients
have no roads by id for every lane yet, and the arc gave most of it (above). (b) The fleets are still whole blocks
per fleet (now as changes), not entities with bands; the lorries' block changes most (350 - 550 B/s near the quarry
road). (c) Players' states go to everybody 30 times a second (48 bytes: the other session's path, untouched).
(d) Events other than an NPC's shot go to everybody. (e) The rate is one number for all clients (the hook); no
setting, no measuring of the link. (f) A client's fog or haze does not shrink his radii - only his height widens
them. (g) No acceleration in the motion: a car that brakes or pulls away is told at its band's rate while it does.
(h) Seen with two instances only (a host and one client, standing at the service station); 8 clients only in
`vibe_server` (pretended clients, no sockets, no loss); no run with `VIBE_NET_LAG` / `VIBE_NET_LOSS` in the game
(the unit tests lose 30 % of the packets and of the acknowledgements).

### The second round: the players' states, the acceleration, haze, the notice (2026-12-13, agent "netint2"; protocol 60)

The owner's follow-up: verify in the game what the first round left open; the players' states - the largest item left,
1.86 kB/s a client and player - under the same scheme; haze shrinks a client's radius; an acceleration in the motion;
a join refused for another protocol said on the screen.

**1. The players' states** (`engine/net/player_stream.h`; `net.cpp` only frames and schedules). Until protocol 57 the
host sent every client every other player's whole `PackedState` (48 bytes + 8) thirty times a second, and each client
its own to the host. Now, with `PackedState` itself, `pack_state` / `unpack_state`, `SnapBuffer` and everything the
animation reads (`body_drive.h`, `net_anim.h`) untouched - they are handed the same struct stream:

- *A difference to what the receiver acknowledged* (`state_delta`, `state_write`, `state_read`): a mask of 17 fields
  and those that differ. The place as millimetres from the acknowledged place (10 or 14 bits a component, else the
  floats), the velocity in 1/256 m/s for the components that changed (else the floats), everything else to the bit.
  What the receiver reads is `cur` except the place (within half a millimetre) and the velocity (within 2 mm/s); a
  velocity of exactly 0 stays 0. Somebody who stands is no record at all.
- *The stream* (`PlayerFeed`, `PlayerRx`): a packet is `seq 8 | base? 1 [base seq 8] | alive? 1 [mask 16] | n 5 |
  records` after `ack? 1 | ack 8` (the newest packet of the OTHER direction this side took in - each direction's
  acknowledgement rides on the other's packets). A record: `slot 4 | named 1 [id 32] | thin 1 | back? 1 [ms 11] |
  the state` (whole when named, else against the base's state of that slot). Both sides keep the last 32 packets'
  tables (16 slots: id, time, state); a packet is the base's table with its records put in, on both sides alike. The
  base is always one the receiver SAID it has, so a lost packet delays and never breaks; whatever differs from the base
  goes again by itself. More than 30 packets without a word: whole states. A packet whose base the receiver does not
  hold is not taken in and not acknowledged. A stream belongs to its connection (a new connection: both sides anew).
- *The frame*: `kMsgSnap` (host to a client) and `kMsgState` (a client's own, one record) are `type 1 | time 4 | bits`.
  The time is the session clock as before (the client's clock sync reads it off every `kMsgSnap`). With nothing to say a
  beat goes ten times a second (9 bytes: the clock, the acknowledgement, who is alive); `alive` is who the host still
  hears from - a client keeps a silent player fresh by it, as the repeated state did before.
- *A rate per receiver* (`ps_band`): **near** - within 80 m (as they will be in 1.5 s by both velocities), in the same
  car, in the receiver's sights or the receiver in his (the aim ray within 3.5 m, as far as he is told at all): every
  state; **mid** to 300 m: ten a second at most; **far** to 1500 m x the receiver's `see` (below: height widens, haze
  shrinks): two a second at most; **beyond**: one in two seconds - NOT nothing, because the map draws every player's
  dot (`ui_map.cpp`); it costs 3 B/s a player. 12 % of hysteresis. What is no movement - a shot (`shot_seq`), health,
  weapon, flags, the car, the body, a seat - goes at once in any band but the last.
- *Carried on between tellings* (`PsCarry`, `ps_carry_right`): a record of mid and beyond carries the `thin` bit. The
  receiver then hands `SnapBuffer` a state every 100 ms between two tellings - the told one moved on along its velocity,
  for a second at most - so its own 250 ms of carrying on never runs out and he never stands (they go in beside
  `add()`: no arrival, the lag and the present clock are the told states'; a told state older than what was made up
  replaces it). The sender does the same sum and tells him again only when it is wrong by more than `ps_tol` (10 cm,
  2.5 mm a metre, 3 m at most), his aim by 3 / 7 degrees, his keys, wish or stance changed - or after 0.7 s if he moves.
  The animation path allows it because its inputs (`move`, `wish_yaw`, `wish_push`, the aim) are held, not extrapolated.

**2. The acceleration** (`replication.h` `Motion::accel`, `pace_at`, `kAccelS`; `views.cpp` `view_accel`). A motion has
a seventh field: m/s2 along its way. `predict` changes the pace by it for 2 s at most and never through standing
still: a car that brakes stops on the client where the server's sum says, and "it stands where he has it going" is
asked of the pace he carries it on at NOW. Measured from a car's last five paces, only when they all rise or all
fall (a pace that swells and ebbs round its mean - a coarser level of simulation - is none), from 0.5 m/s2; the
eased pace is told three steps on (it runs that far behind one that changes evenly). Unit test: a car that brakes
to a stop, stands and pulls away - told 26 times, 45 and more without.

**3. Haze and fog** (`replication.h` `visibility_m`, `see_of_visibility`, `see_of`; `npc_world.cpp`). `Viewer::see` is
`see_of_height` x what the air leaves: the distance at which the air leaves 5 % of contrast, from the two things the
renderer thickens it with - the haze near the ground (`ground_haze.glsl` `kGroundHazeClear` x `env_->haze_k`) and the
fog volume (`rt_.fog_density`, which carries the weather, thinning by `fog_height_falloff` over a metre above the
water). Under 1000 m the radii shrink in proportion, never under half (`kSeeMin`: lamps carry further than shapes);
14 km on a clear day, 220 m in the Fog type at the water, 1.8 km at 30 m over it; 400 m over a fog the volume is gone
and height widens again. The weather and the hour are the host's for everybody, so the host knows each client's air.
The same `see` bounds how far he is told of players (`Session::set_player_see`). KEEP `kHazeClear` in step with the shader.

**4. Another version on the network** (`engine/net/version_notice.h`, `Session::version_notice`, `mp_hud`): each
machine that hears a beacon of another protocol shows, while that game is there and six seconds after, "A game on
this network runs another version (newer / older than this one): it cannot be joined, and it cannot join here. Both
need the same release." - on both sides, since each hears the other. The log says it once as before.

**5. An officer's reload** (`wanted_world.cpp`): the host's `Event::NpcFire` of his magazine's last round carries
`v + 2`; a client then runs the same `reload_until` and his body reloads there too.

**6. Verified in the game - and what that found** (two copies, hidden, at the service station). The first round's
"far commuters as an even car" did NOT hold: the client's picture had 6 - 9 leaps of a car a second, 20 - 38 m each
(`[netaudit] picture`). Traced (`VIBE_NET_TRACE_VIEW`): the world does not only leap - a car 300 - 900 m from the
players is put on 30 m, stands a second, goes evenly for a second, is put on again (the world's own picture cuts
when a stretch is longer than it allows, `npc_step.cpp` `show`; the HOST's picture has those leaps too, 1 - 4 a
second - the NPC world's, not the replication's), at 24.6 m/s on average where `View::speed` says 18.7; every leap
after an even stretch went out as a leap. The even car is now a car of its own (`views.cpp`): from the first leap it
drives behind the world's car along its heading at that car's speed times a gear (a quarter up when it has fallen
55 m behind, a quarter down when ahead, at most every 1.5 s), never in a jump unless the world put its car
somewhere else (80 m behind, 30 m ahead, 25 m beside), and is the world's car again when that has not leapt for
six seconds and it has caught up.

(2026-12-13, agent "carshow": the NPC world's own leaps are cured at their source - "Cars shown where they are, evenly, at every level of simulation" under the crash rounds: a car is carried on along its measured way between its steps, and `View::speed` is the pace shown. The even car above is left in place; nothing starts it now.)

With that: also what stood and goes (or went and stands) is told within 250 ms whatever its band (`kStopGoMs` - a
car 500 - 800 m off that pulled away was told up to a second late and then crossed 17 m in a fifth of a second), and
a correction fades in over 200 ms OR as long as it takes at the car's pace + 5 m/s, 1.2 s at most (`Snap::blend`).

**Measured in the game** (`tools/dev/lan_pair.sh`, both copies hidden, host and client standing at the service
station, 641 entities, 142 told; `VIBE_LOG_NET=1`, 45 - 50 s each; before = protocol 57 as the first round left it):

| host -> one client, B/s | before | after |
|---|---|---|
| players' states (`kMsgSnap`) | 1866 | **85** (both stand: the beat; the host walking and sprinting: 200 - 290) |
| the world's packets (`kMsgSnapshot`) | 756 | 740 |
| the fleets: lorries + road works + ambulances + taxiing | 116 + 15 + 14 + 7 | 122 + 15 + 14 + 8 |
| weather and clock, events | 105 | 105 |
| all | **2880** | **1089** |
| the client -> the host, all (its state, its acknowledgements) | 1821 | 150 |

The world's packets did not shrink: at this place most motions are far cars' places (1090 of 2081 in 47 s) - cars
at the coarser levels of simulation whose way no sum predicts; the acceleration counts where cars brake and pull
away near a client (the unit test, the harness). The client's picture of the cars (`[netaudit] picture`): before, 44
of 50 seconds had a car leaping (6 - 9 leaps a second, 20 - 38 m); after, with 80 ms of lag each way and 5 % of the
packets lost (`VIBE_NET_LAG=80 VIBE_NET_LOSS=5`), 6 single jumps of 4 - 17 m in 40 s, all of cars 280 - 920 m off,
most of them a standing car put back where the world has it. The remote player (the host walking and sprinting
about, scripted): no jump and no standing frame near him, with the bad link too; seen from 155 m (the mid band, told
100 times in 20 s, carried on between) none for 16 s - then a jump of 14 m and three of 0.6 - 2 m where he went
over a kerb or a ledge: the buffer's vertical velocity (two states' heights) carried on for a second. Mended (a
thinned state keeps the velocity it was told with; unit test with kerbs and a ledge) - AFTER the last paired run:
not seen in the game again. The notice: one copy with `VIBE_TEST_NET_NOTICE=1`, picture taken.

*In `vibe_server assets/world/home.server.level 120 <n> mix`* (as the first round; B/s after the first five seconds):

| | before (57) | after |
|---|---|---|
| the world: stands / drives / flies | 516 / 376 / 463 | 476 / 315 / 439 |
| the world: 2 clients, 8 clients, all of the host's | 892, 3622 | 793, 3305 |
| players' states, 2 clients: each / all of the host's | 1860 / 3720 | 95 - 108 / 204 |
| players' states, 8 clients: each / all of the host's | 11940 / 95520 | 152 - 338 / 1797 |

(The pretended clients move all the time - the standing ones a slow circle - and are 150 m to kilometres apart.)

**The review of 2026-12-13, taken in.** (1) A client that joins anew on a new connection: the host's record of what
he was told begins anew (`Session::player_epoch`, `car_interest.h` `JoinEpochs`, `server_world.cpp`) - it was kept, and
everything that stood still was never told to him again. (2) A driven car told seldom is carried on as long as its
states are apart and a quarter more (`CarBuffer::carry_ms`; it was 250 ms against states 480 ms apart beyond 1.2 km:
stop-go). (3) The cut flag is "since what he acknowledged", so a lost packet does not lose it; a car's lights and its
work's byte (siren, a tipper's body) are in what "as it stood" is judged by (`car_look_bytes`); a packet into which
no record fitted goes as a beat (a head with no records read as damage); several games of another version are each
said once. (4) The near-only event filter asks first whether the event carries a place (`event_has_place`).
(5) NOT done: the host moves a traffic car's physics body where the agent IS, ten times a second
(`jeep.cpp`, `npc::World::view_now`, the crash rounds' code) - a per-frame place for it is that code's to make, not
the replication's view layer (which only tells clients).

**Files.** `src/engine/net/player_stream.h`, `version_notice.h` (new), `net.cpp`, `net.h`, `net_state.h` (60),
`src/server/replication.{h,cpp}`, `views.{h,cpp}`, `vk_engine/net/server_world.cpp`, `net_audit.cpp`, `multiplayer.cpp`,
`npc_world.cpp`, `people/wanted_world.cpp`, `tools/server/server_main.cpp`, `engine/net/car_interest.h`, `tests/test_netint.cpp` (`[netint]`, 23 cases).

**Hooks.** `VIBE_NET_TRACE_VIEW=<n>[,<n>..]`: the host logs those views every step, as the world has them and as
the clients are told them. `VIBE_TEST_NET_NOTICE=1`: as if a game of a newer version were on the network.
`VIBE_SERVER_FOG=<metres>` (`vibe_server`): every pretended client sees that far. `VIBE_LOG_NET=1` now also says the
players' states per client (packets, bytes, states by band) and each jump of a car in the picture (the first hundred).
`vibe_server ... mix` now also runs the players' stream between its pretended clients.

**Not done / open.** (a) The fleets are still blocks per fleet (as changes): together 150 B/s at the service station
(the lorries 115); making them banded entities needs each fleet's own state taken apart on the client
(`npc::Quarry::apply` and its like take the whole block) - not small, left. (b) No table of paths. (c) Events other
than an NPC's shot go to everybody. (d) The rate is one number for all clients. (e) Darkness alone shrinks nothing
(only what the air does). (f) A client's own state goes to the host at every change (the host needs it for
everybody); only as differences. (g) The world's own leaps of far cars on the HOST's screen (above) are the NPC
world's to mend.

## Animals and dancing (2026-12-23)

- **Animals**: nothing is sent. A calm animal follows a plan that comes from its square, its number and the session's clock (`npc/wildlife.h` `plan_of`), so every machine has it in the same
  place. Players, people, cars and shots frighten it on each machine alike; calm again, it walks back to its plan. `tests/test_wildlife.cpp` runs two players' worlds next to each other.
- **Dancing**: `PlayerState::dance` travels in the byte that names a seat, for a player who sits on none (no change of protocol). Not yet tried with two machines.
