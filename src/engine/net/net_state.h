// What is replicated about a player, how it is packed for the wire, how received states are
// buffered and sampled, and how action events are de-duplicated and released in step with the
// (delayed) picture. No sockets and no engine types in here: all of it is tested directly.
//
// Animation is reconstructed from these fields on every machine; no bones, clip names or
// pose-search results are ever sent.
#pragma once

#include "engine/net/player_state.h"
#include "engine/aircraft_types.h"
#include "npc/car_kinds.h"
#include "npc/limits.h"        // (npc::kMaxAgents, kMaxViews; NOT npc/npc.h: 130 files read this header)
#include "npc/car_kinds.h"     // (npc::kCarKinds)

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <deque>
#include <vector>

namespace vibe::net {

// 66 moves the first commuter to slot 640, leaving room for the island garrison.
constexpr uint8_t  kProtocolVersion = 79; // 79: 64 more agents, the crews at their posts (npc/limits.h). 78: The weather says which place it is for (WorldState::at).
          // 76: The megalodon: a third kind of shark, and the mood Breach (75: six speedboats).
          // 71: Football rosters shift the first commuter view by 32.
          // 67: Damage 9 shares tyre shoulders, carcass heat and flat spots at the previous packet size.
          // 61: A STRUCK CAR'S TILT (2026-12-14, crashes round 6: engine/car_tilt_net.h): Event::CarTilt (23) - the machine whose cage struck an NPC car tells its pitch, roll and lying (to = its view, a = pitch, roll, lying, b = their rates); the others step it on between. 60: 60: THE PLAYERS' STATES PER RECEIVER, AND A MOTION'S ACCELERATION (2026-12-13, agent netint2: engine/net/player_stream.h, server/replication.h; docs/ARCHITECTURE.md "LAN: what each player is told"): kMsgState and kMsgSnap are a time and bits - a state as what changed against the one the receiver acknowledged (PackedState itself is as it was: 48 bytes, the same fields), each client told of each other player at a rate by how near he is, a player told seldom carried on by the receiver; kMsgSnapshot's motion has a seventh field, the acceleration along its way (8 bits, 0.1 m/s2), its mask 7 bits; an Event::NpcFire's v + 2 = that officer's last round, he reloads. 59: THE POLICE STATION (2026-12-13, agent stationplay: npc/station_fleet.h, vk_engine/people/custody_world.cpp): npc::kMaxAgents 429 -> 451 (its 14 people, its four cars and their officers) - every view from the commuters on has another number; Event::Custody (22): the host tells a player's machine that he was arrested. (58: another round's.) 57: WHAT EACH PLAYER IS TOLD, IN BITS (2026-12-13, agent netint: server/replication.h, server/bits.h, engine/net/car_interest.h; docs/ARCHITECTURE.md "LAN: what each player is told"): kMsgSnapshot is a stream of bits - an entity named once and a slot of that client from then on, its place in the client's own cell at 2 / 8 / 32 cm, its motion (heading, speed, turn, slope) by which the client carries it on, only the fields that changed against what he acknowledged; a beat of 8 bytes; a late packet is not acknowledged. The players' cars' states go to each client by how far the car is from him, an armed NPC's shot (Event::NpcFire) only to who is within 1.5 km. 56: A PLAYER'S BODY IS DRIVEN AS HIS OWN (2026-12-13, agent lananim: engine/body_drive.h, net_anim.h drive_to_state / drive_from_state): PlayerState::yaw / pitch are always the AIM (from the eye to what the crosshair is on - never the hips' yaw: the receiver turns the hips by the sender's own rule), aim_dist (metres to that point: the bore goes through it), wish_yaw / wish_push (the way and the share of the pace the keys or the STICK ask for) and kFlagFaceView (the sender's setting third_person_strafe) - PackedState 48 bytes. 55: A PLAYER'S OUTFIT (2026-12-11, agent uniform: VulkanEngine::player_outfit_set - Ritler's field uniform): PlayerState::outfit, which of his identity's outfits he wears (0 his first) - in PackedState::body's bits 4..6 (the body's choice in bits 0..3; PackedState still 45 bytes). 53: A PLAYER ON A SEAT (2026-12-10, vk_engine/player/seat.cpp, state/player_seat.h): PlayerState::seat (on, getting up, the kind), seat_t (how far he sat down or got up) and the seat (its point and way) - PackedState 45 bytes. 52: THE SHOPPING CENTRE'S ROADS (2026-12-10, npc/crossing.h, vk_engine/places/signals.cpp): up to 429 agents (the bus stops at the centre: seven riders more - the commuters' view numbers begin 7 later), two junctions of lights more (by name: "mall-main", "mall-east", three phases), a quarter of the commuters drive to the shopping centre. 51: THE TOW YARD'S TRUCKS (2026-12-10, npc/works.h): a recovery truck's phase may be Yard or Set (kMsgWorks' T block - it brings the wreck to the tow yard and sets it down in a bay). 50: WANTED (2026-12-10, game/wanted.h, vk_engine/people/wanted_world.cpp): Event::NpcFire - an armed NPC fired (to = its view, a = the muzzle, b = the shot's way; v = 1 the shot hit), Event::Wanted - a player's stars as the host decides them (to = the player, v = stars, b[0] = 1 searching, b[1] = an arrest's fine). 49: THE SHOPPING CENTRE'S PEOPLE (2026-12-10, agent mall2: pkg:mall/mall.nav): up to 422 agents (its 56 people: 20 clerks, 28 shoppers, 8 talking in groups - the commuters' view numbers begin 56 later). 48: A PLAYER'S BODY (2026-12-08, the MetaHumans' stage 1: engine/mh_people.h): PlayerState::body - 0 the soldier, 1 the MetaHuman man, 2 the woman (settings player_mh; PackedState 39 bytes). 47: THE AIRBASE'S STAFF LANE (2026-12-07): a boom more (by name: "the airbase's staff lane"), the commuters who live at the airfield come in by their own lane (another route through the commuters' lanes), the way out's boom stays up for the car that follows. 46: THE SPOTTERS' VIEWPOINT AND THE AIRFIELD (2026-12-07): up to 366 agents (the viewpoint's vendor and spotters - the commuters' view numbers begin 30 later), what people carry may be binoculars (8) or a camera (9), three players' cars more (parked at the viewpoint), the commuters who live at the airfield park in its staff car park (their cars stand in its bays while home), a junction of lights more (the airfield's mouth, by name), the road works' vehicles are in the one space. 45: THE BEACH'S BIGGER CAR PARK (2026-12-07, npc/beach_day.h): up to 336 agents (the guests come in 12 cars, 6 before - the commuters' view numbers begin 6 later). 44: THE POWER STATION (2026-12-06, engine/power_station.h): up to 330 agents (its 30 guards and staff - the commuters' view numbers begin 30 later), two booms more (by name, as all). 43 was: THE BEACH BAR'S EVENING (2026-12-06, npc/beach_day.h): up to 300 agents (22 more evening guests and a DJ), stand styles 13 (dancing) and 14 (at the decks); 42 was: 42: THE BEACH (2026-12-06, npc/beach_day.h, npc/npc_beach.cpp): the NPC world has up to 276 agents (npc::kMaxAgents: the beach's 36 people came with 270 and no new number - two builds whose commuters' view numbers begin at different places must refuse each other; now the guests' 6 cars too), a seated person's style may be 5 (lying on a sunbed) or 6 (on a towel), and bit 7 of a beach person's look says staff. 41: THE CRASH SPECTACLE (engine/car_crashfx.h, 2026-12-05): Event::CarFx - a wheel torn off (how it was thrown), a pane's crack and burst, an engine fire's stage, told by the machine that speaks for the car; a car's damage in format 6 (the panes' cracks, the fire). 40: EVERY VEHICLE WITH WHEELS IS DRIVABLE (2026-12-05, docs/ARCHITECTURE.md): NpcCarTaken::kind may be npc::kRoller (a road works' roller, npc/car_kinds.h - no kind of the traffic), kMaxCars 64 (the airfield's six vehicles are players' cars from the start). 39: WHAT A LATE JOINER HAS MISSED (engine/net/join_state.h, 2026-12-05 review): kMsgJoin is 'J' 2 - the craters, then the roadside things fallen or dark (by id, where they lie), the AA vehicles destroyed (by their place) and the aircraft's damage. AN AA VEHICLE IS KNOWN BY ITS PLACE (Event::Air EvAaDown: a = where it stood; EvMslLaunch: the launcher nearest a), A DOOR BY ITS KEY (server/world.h unique_name_ids: server::Cls::Door ids and Event::Door to), not by their place in a list. 38: THE TYRE WALLS (engine/tyre_wall.h, vk_engine/places/tyre_walls.cpp): Event::PropBreak with to's top byte 8 is a stack or a tyre of the race track's walls (woken, kicked by a client's car, its pose, at rest, split, put back; the host's word). 37: NO CAR BY ITS NUMBER ALONE (net.h, 2026-12-05 late): a car's damage (kMsgCarDamage: the key in two bytes before encode's), getting in and out (Event::CarEntry: the key in to's high 16 bits), the car a passenger rides in (PlayerState::ride_key; PackedState 38 bytes) and the host's "who drives it" all name the car by its key; a client's weather request carries the host's clock while the host has none running. 36: A CAR IS KNOWN BY ITS KEY (car_key_*): PackedCar carries the car's key (50 bytes) and a receiver whose car of that number is another one looks it up by key or leaves the state alone; NpcCarTaken carries its paint's flags (Event::b[2]: the military police's olive) so every machine and a late joiner paint it alike. 35: EMPTY HANDS AND BEDS (game/weapon_select.h, game/sleep.h): PlayerState::weapon 3 = nothing in the hands; kFlagSleep = asleep in a bed (the host moves the clock when every player is). 34: THE RECOVERY TRUCKS (npc/works.h Tow): kMsgWorks has a 'T' block (each truck, its bed's tilt, the wreck on it); a team's vehicle taken by a player (Car::gone); the jeep and the recovery truck are shown kinds (npc/car_kinds.h car_show_kind: an SUV / a truck whose look says so); one players' car more (a third jeep; the recovery truck's model is the depot's, not a players' car). 33: WHAT BREAKS BESIDE THE ROAD (engine/prop_break.h, vk_engine/places/roadside_break.cpp): Event::PropBreak - a sign, a lamp, a post that fell (to = its id, a = how fast it left, b = its spin, v = why: 0 a car, 1 shots, 2 a blast; 3 a lamp shot dark). 32: THE FLOWN AIRCRAFT'S WEAPONS (vk_engine/vehicles/air_combat.cpp): Event::Air - its gun, bombs, flares, the missiles the AA fires at it and their end, its damage, its being a target, an AA vehicle destroyed. 31: THE ROAD WORKS (npc/works.h): kMsgWorks, the teams' vehicles, crews, cones, the hole's fill and the patches laid, four a second to clients near them. 30: THE DOORS (npc/door.h): server::Cls::Door in a client's packets (the wish and the opening in a byte, a locked one's tries in a second), Event::Door (a client's press of the key at one). 29: a car's style flags whole on the wire (the ambulance and light-bar flags were cut off). 28: the diner's jukebox is one for everybody (Event Juke: which record began when by the session's clock). 27: a light and a boom are known by their name (server/world.h name_id), not by the order they were made in; Event::SharkHit (a client shoots a shark: the host applies it); the ambulances and the lorries four a second only to clients within 1.5 km. 26: THE SERVER MODULE (src/server): the NPC world, the traffic lights, the booms, the flares and the sharks go to each client as its own packets of what is near it (kMsgSnapshot, acknowledged: kMsgSnapshotAck) - the one block of the whole NPC world (kMsgNpc) is gone; what a late joiner missed (kMsgJoin); Event::Crater. 25: cars crumple (engine/car_deform.h): a car's damage in format 5 (deep dents with their folds' seed, the wheels' alignment), Event::CarImpact (a blow to an NPC car). (The muscle car is no kind of the wire's: a saloon whose look says so - npc/car_kinds.h car_show_kind; two more players' cars stand after the tipper.) 24: a twelfth kind of car, the shuttle bus as a players' car (npc/car_kinds.h kBus: a car's look is kind + 12 x paint) - every bus can be taken. 23: the crowd (npc/crowd.h) - the NPC world's wire format 8: a person's mood and its manner in one more byte (31 bytes a view). 22:every road vehicle can be taken (NpcCarTaken::agent is a view number in two bytes - a commuter, an ambulance, a lorry - the high byte in Event::b[1]) and a car carries its own work (CarState::extra: an ambulance's siren, a tipper's body and load; PackedCar 48 bytes). 21: the quarry's lorries (kMsgQuarry: npc/quarry.h serialize) and an eleventh kind of car (npc/car_kinds.h kTipper: a car's look is kind + 11 x paint; the players' cars at the start are 16). 20: the commuters (npc/commute.h): the NPC world sends up to kMaxViews (830) views, wire format 7 - two-byte ids and cars (kNoCar), 30 bytes a view, those not in the world left out. 19: the ambulances (kMsgMedic: npc/medic.h serialize) and a tenth kind of car (npc/car_kinds.h kAmbulance: a car's look is kind + 10 x paint; the players' cars at the start are 15). 18: up to 230 agents in the NPC world (the hikers). 17: the aircraft players fly (kMsgPlane, PackedPlane). 16: getting in and out of a car (Event::CarEntry: the others play the same sequence) and a passenger leaning out of the window to shoot (PackedState::lean). 15: a car's damage (kMsgCarDamage: engine/car_damage.h encode, a few hundred bytes when it changes). 14: the NPC world may have 200 agents (the airfield's people). 13: nine kinds of car (npc/car_kinds.h: an NPC car's look is kind + 9 x paint, NpcCarTaken::kind up to 8; the players' cars at the start are 14). 12: the NPC world's wire format 6 (what people carry: 28 bytes an agent, acts PutDown / PickUp). 11: the rocket's launch and flight (Event::Rocket). 2: packed state with weapon / input / shot counter, stamped events. 3: cars. 4: the weapon byte also says which car a player rides in. 5: the NPC world (kMsgNpc). 6: its wire format 4 (styles, runners). 7: shots at NPCs and their cars taken, as events. 8: NpcHit may name somebody who sits in a car, or a car (its driver); a car with people in it can be taken. 9: the NPC world's wire format 5 (a car's speed in thirds of a m/s, its kind and siren in the style bits), NpcCarPush. 10: the NPC world may have 160 agents (the same 27 bytes each), and people have styles 4 (sitting) and 5..7 (standing)
                                               // 54: THE SHOPPING CENTRE'S CROSSROADS (2026-12-11, agent "mallx": npc/crossing.h cx_plan, places/signals.cpp): the junction mall-main has four approaches and five phases (3: the near way's protected turn, 4: the road works depot's way out) - a light's phase number means more than an older build knows. 53: A PLAYER ON A SEAT (2026-12-10, vk_engine/player/seat.cpp, state/player_seat.h): PlayerState::seat (on, getting up, the kind), seat_t (how far he sat down or got up) and the seat (its point and way) - PackedState 45 bytes. 52: THE SHOPPING CENTRE'S ROADS (2026-12-10, npc/crossing.h, vk_engine/places/signals.cpp): up to 429 agents (the bus stops at the centre: seven riders more - the commuters' view numbers begin 7 later), two junctions of lights more (by name: "mall-main", "mall-east", three phases), a quarter of the commuters drive to the shopping centre. 51: THE TOW YARD'S TRUCKS (2026-12-10, npc/works.h): a recovery truck's phase may be Yard or Set (kMsgWorks' T block - it brings the wreck to the tow yard and sets it down in a bay). 50: WANTED (2026-12-10, game/wanted.h, vk_engine/people/wanted_world.cpp): Event::NpcFire - an armed NPC fired (to = its view, a = the muzzle, b = the shot's way; v = 1 the shot hit), Event::Wanted - a player's stars as the host decides them (to = the player, v = stars, b[0] = 1 searching, b[1] = an arrest's fine). 49: THE SHOPPING CENTRE'S PEOPLE (2026-12-10, agent mall2: pkg:mall/mall.nav): up to 422 agents (its 56 people: 20 clerks, 28 shoppers, 8 talking in groups - the commuters' view numbers begin 56 later). 48: A PLAYER'S BODY (2026-12-08, the MetaHumans' stage 1: engine/mh_people.h): PlayerState::body - 0 the soldier, 1 the MetaHuman man, 2 the woman (settings player_mh; PackedState 39 bytes). 47: THE AIRBASE'S STAFF LANE (2026-12-07): a boom more (by name: "the airbase's staff lane"), the commuters who live at the airfield come in by their own lane (another route through the commuters' lanes), the way out's boom stays up for the car that follows. 46: THE SPOTTERS' VIEWPOINT AND THE AIRFIELD (2026-12-07): up to 366 agents (the viewpoint's vendor and spotters - the commuters' view numbers begin 30 later), what people carry may be binoculars (8) or a camera (9), three players' cars more (parked at the viewpoint), the commuters who live at the airfield park in its staff car park (their cars stand in its bays while home), a junction of lights more (the airfield's mouth, by name), the road works' vehicles are in the one space. 45: THE BEACH'S BIGGER CAR PARK (2026-12-07, npc/beach_day.h): up to 336 agents (the guests come in 12 cars, 6 before - the commuters' view numbers begin 6 later). 44: THE POWER STATION (2026-12-06, engine/power_station.h): up to 330 agents (its 30 guards and staff - the commuters' view numbers begin 30 later), two booms more (by name, as all). 43 was: THE BEACH BAR'S EVENING (2026-12-06, npc/beach_day.h): up to 300 agents (22 more evening guests and a DJ), stand styles 13 (dancing) and 14 (at the decks); 42 was: 42: THE BEACH (2026-12-06, npc/beach_day.h, npc/npc_beach.cpp): the NPC world has up to 276 agents (npc::kMaxAgents: the beach's 36 people came with 270 and no new number - two builds whose commuters' view numbers begin at different places must refuse each other; now the guests' 6 cars too), a seated person's style may be 5 (lying on a sunbed) or 6 (on a towel), and bit 7 of a beach person's look says staff. 41: THE CRASH SPECTACLE (engine/car_crashfx.h, 2026-12-05): Event::CarFx - a wheel torn off (how it was thrown), a pane's crack and burst, an engine fire's stage, told by the machine that speaks for the car; a car's damage in format 6 (the panes' cracks, the fire). 40: EVERY VEHICLE WITH WHEELS IS DRIVABLE (2026-12-05, docs/ARCHITECTURE.md): NpcCarTaken::kind may be npc::kRoller (a road works' roller, npc/car_kinds.h - no kind of the traffic), kMaxCars 64 (the airfield's six vehicles are players' cars from the start). 39: WHAT A LATE JOINER HAS MISSED (engine/net/join_state.h, 2026-12-05 review): kMsgJoin is 'J' 2 - the craters, then the roadside things fallen or dark (by id, where they lie), the AA vehicles destroyed (by their place) and the aircraft's damage. AN AA VEHICLE IS KNOWN BY ITS PLACE (Event::Air EvAaDown: a = where it stood; EvMslLaunch: the launcher nearest a), A DOOR BY ITS KEY (server/world.h unique_name_ids: server::Cls::Door ids and Event::Door to), not by their place in a list. 38: THE TYRE WALLS (engine/tyre_wall.h, vk_engine/places/tyre_walls.cpp): Event::PropBreak with to's top byte 8 is a stack or a tyre of the race track's walls (woken, kicked by a client's car, its pose, at rest, split, put back; the host's word). 37: NO CAR BY ITS NUMBER ALONE (net.h, 2026-12-05 late): a car's damage (kMsgCarDamage: the key in two bytes before encode's), getting in and out (Event::CarEntry: the key in to's high 16 bits), the car a passenger rides in (PlayerState::ride_key; PackedState 38 bytes) and the host's "who drives it" all name the car by its key; a client's weather request carries the host's clock while the host has none running. 36: A CAR IS KNOWN BY ITS KEY (car_key_*): PackedCar carries the car's key (50 bytes) and a receiver whose car of that number is another one looks it up by key or leaves the state alone; NpcCarTaken carries its paint's flags (Event::b[2]: the military police's olive) so every machine and a late joiner paint it alike. 35: EMPTY HANDS AND BEDS (game/weapon_select.h, game/sleep.h): PlayerState::weapon 3 = nothing in the hands; kFlagSleep = asleep in a bed (the host moves the clock when every player is). 34: THE RECOVERY TRUCKS (npc/works.h Tow): kMsgWorks has a 'T' block (each truck, its bed's tilt, the wreck on it); a team's vehicle taken by a player (Car::gone); the jeep and the recovery truck are shown kinds (npc/car_kinds.h car_show_kind: an SUV / a truck whose look says so); one players' car more (a third jeep; the recovery truck's model is the depot's, not a players' car). 33: WHAT BREAKS BESIDE THE ROAD (engine/prop_break.h, vk_engine/places/roadside_break.cpp): Event::PropBreak - a sign, a lamp, a post that fell (to = its id, a = how fast it left, b = its spin, v = why: 0 a car, 1 shots, 2 a blast; 3 a lamp shot dark). 32: THE FLOWN AIRCRAFT'S WEAPONS (vk_engine/vehicles/air_combat.cpp): Event::Air - its gun, bombs, flares, the missiles the AA fires at it and their end, its damage, its being a target, an AA vehicle destroyed. 31: THE ROAD WORKS (npc/works.h): kMsgWorks, the teams' vehicles, crews, cones, the hole's fill and the patches laid, four a second to clients near them. 30: THE DOORS (npc/door.h): server::Cls::Door in a client's packets (the wish and the opening in a byte, a locked one's tries in a second), Event::Door (a client's press of the key at one). 29: a car's style flags whole on the wire (the ambulance and light-bar flags were cut off). 28: the diner's jukebox is one for everybody (Event Juke: which record began when by the session's clock). 27: a light and a boom are known by their name (server/world.h name_id), not by the order they were made in; Event::SharkHit (a client shoots a shark: the host applies it); the ambulances and the lorries four a second only to clients within 1.5 km. 26: THE SERVER MODULE (src/server): the NPC world, the traffic lights, the booms, the flares and the sharks go to each client as its own packets of what is near it (kMsgSnapshot, acknowledged: kMsgSnapshotAck) - the one block of the whole NPC world (kMsgNpc) is gone; what a late joiner missed (kMsgJoin); Event::Crater. 25: cars crumple (engine/car_deform.h): a car's damage in format 5 (deep dents with their folds' seed, the wheels' alignment), Event::CarImpact (a blow to an NPC car). (The muscle car is no kind of the wire's: a saloon whose look says so - npc/car_kinds.h car_show_kind; two more players' cars stand after the tipper.) 24: a twelfth kind of car, the shuttle bus as a players' car (npc/car_kinds.h kBus: a car's look is kind + 12 x paint) - every bus can be taken. 23: the crowd (npc/crowd.h) - the NPC world's wire format 8: a person's mood and its manner in one more byte (31 bytes a view). 22:every road vehicle can be taken (NpcCarTaken::agent is a view number in two bytes - a commuter, an ambulance, a lorry - the high byte in Event::b[1]) and a car carries its own work (CarState::extra: an ambulance's siren, a tipper's body and load; PackedCar 48 bytes). 21: the quarry's lorries (kMsgQuarry: npc/quarry.h serialize) and an eleventh kind of car (npc/car_kinds.h kTipper: a car's look is kind + 11 x paint; the players' cars at the start are 16). 20: the commuters (npc/commute.h): the NPC world sends up to kMaxViews (830) views, wire format 7 - two-byte ids and cars (kNoCar), 30 bytes a view, those not in the world left out. 19: the ambulances (kMsgMedic: npc/medic.h serialize) and a tenth kind of car (npc/car_kinds.h kAmbulance: a car's look is kind + 10 x paint; the players' cars at the start are 15). 18: up to 230 agents in the NPC world (the hikers). 17: the aircraft players fly (kMsgPlane, PackedPlane). 16: getting in and out of a car (Event::CarEntry: the others play the same sequence) and a passenger leaning out of the window to shoot (PackedState::lean). 15: a car's damage (kMsgCarDamage: engine/car_damage.h encode, a few hundred bytes when it changes). 14: the NPC world may have 200 agents (the airfield's people). 13: nine kinds of car (npc/car_kinds.h: an NPC car's look is kind + 9 x paint, NpcCarTaken::kind up to 8; the players' cars at the start are 14). 12: the NPC world's wire format 6 (what people carry: 28 bytes an agent, acts PutDown / PickUp). 11: the rocket's launch and flight (Event::Rocket). 2: packed state with weapon / input / shot counter, stamped events. 3: cars. 4: the weapon byte also says which car a player rides in. 5: the NPC world (kMsgNpc). 6: its wire format 4 (styles, runners). 7: shots at NPCs and their cars taken, as events. 8: NpcHit may name somebody who sits in a car, or a car (its driver); a car with people in it can be taken. 9: the NPC world's wire format 5 (a car's speed in thirds of a m/s, its kind and siren in the style bits), NpcCarPush. 10: the NPC world may have 160 agents (the same 27 bytes each), and people have styles 4 (sitting) and 5..7 (standing)
constexpr uint32_t kInterpDelayMs = 100;       // remote players are shown at least this far in the past
constexpr uint32_t kMaxInterpDelayMs = 500;    // ... and at most this far, however slow the link
constexpr uint32_t kMaxExtrapolateMs = 250;    // nothing newer: carry on along the last velocity this long at most
constexpr float    kTeleportDistance = 6.0f;   // metres between two states that is a jump, not a movement

// struct PlayerState: engine/net/player_state.h (a header of its own since 2026-12-13 - vk_engine.h holds one by value in
// every drawn body and includes only that; the rest of this header reaches the files that speak to the network).
enum : uint8_t { kFlagGround = 1, kFlagSwim = 2, kFlagTorch = 4, kFlagReload = 8, kFlagTeleport = 16, kFlagAim = 32,
                 kFlagSleep = 64,
                 kFlagFaceView = 128 };      // (protocol 56: the hips always on the aim - the sender's setting third_person_strafe)
                 //      // (asleep in a bed: game/sleep.h - the night passes when every player is)
enum : uint8_t { kMoveFwd = 1, kMoveBack = 2, kMoveLeft = 4, kMoveRight = 8, kMoveSprint = 16, kMoveJump = 32, kMoveCrawl = 64 };

// The wire form. Positions and velocities stay 32-bit floats: the world is a planet (positions
// to 100 km per chart) and free flight reaches kilometres per second. Angles and the crouch
// are quantised: yaw to 2 pi / 65536 (0.0055 degrees), pitch likewise over +-pi/2.
#pragma pack(push, 1)
struct PackedState {
    float    p[3];
    float    v[3];
    int8_t fine_x, fine_z;
    uint16_t yaw;
    int16_t  pitch;
    uint8_t  crouch;
    uint8_t  flags, health, weapon, move;
    uint16_t shot_seq;
    uint8_t  lean;
    uint16_t ride_key;
    uint8_t  body;             // bits 0..3 PlayerState::body, 4..6 PlayerState::outfit, 7 pistol
    // The last nine bytes are either seat + aim + walking intent or a
    // deployed wing. Older peers ignore the wing tag (no seat bit).
    uint8_t  seat, seat_t;     // (protocol 53) PlayerState::seat; seat_t x 255 (on no seat: PlayerState::dance)
    int8_t   seat_off[3];      // the seat's point less p, in 2 cm (+-2.54 m)
    uint8_t  seat_yaw;         // 2 pi / 256
    uint8_t  aim_dist;         // (protocol 56) pack_aim_dist
    uint8_t  wish_yaw;         // 2 pi / 256
    uint8_t  wish_push;        // x 255, a wish never 0
};
struct Event {
    enum Kind : uint8_t { Fire = 1, Hit = 2, Death = 3, Leave = 4, Airstrike = 5,      // Airstrike: a = target, b = run direction
                          NpcHit = 6,        // somebody of the NPC world was shot: to = which (a person - on foot or in a car - or a car: its driver), a = where, b = the shot's direction
                          NpcCarTake = 7,    // a client asks the host for an NPC car that stands: to = which
                          NpcCarTaken = 8,   // that car is a players' car now: from = who gets in, to/a/b = pack_taken()
                          NpcCarPush = 9,    // a client's car struck an NPC car: to = which, a = the change of its velocity (m/s, world), b[0] = of its turning (rad/s); the host's to apply
                          Rocket = 10,       // the rocket (below)
                          CarEntry = 11,     // somebody begins to get into or out of a car (vk_engine/car_entry.cpp): from = who, to = car | door side << 8 (1 right) | out << 9 | in by the other door and along << 10  | the car's key << 16 (protocol 37)
                          CarImpact = 12,
                          Crater = 13,
                          SharkHit = 14,
                          Juke = 15,
                          Door = 16,     // a client pressed the key at a door: to = which (server::World::doors; the host's to apply - npc/door.h)       // the diner's jukebox: to = the session's ms at which record v began (station_detail.cpp; the host repeats it every 8 s)
                          Air = 17 };      // the aircraft players fly (vehicles/air_combat.cpp): to = what | plane << 8 | id << 16 - a gun burst, a bomb, flares, a missile's launch / end / decoy, a hit, its hp, a target for the AA, an AA vehicle destroyed
    static constexpr Kind PropBreak = Kind(18);     // a roadside thing fell or a lamp went dark (roadside_break.cpp): prop_break::pack - to = its id, a = its velocity, b = its spin, v = why
    // (SharkHit: a client's shot struck a shark (the host's are everybody's): to = which, a = where the shot came from, v = the hurt; the host's to apply
    // (Crater: a hole was dug on the sender's machine (craters.cpp make_crater): a = where, v = its size; the others dig it when their eye comes near. CarImpact: a car of the NPC world was struck by a car this machine simulates (vk_engine/car_damage.cpp car_npc_impact): to = which, a = where and b = the way into it, both in that car's own frame, v = the speed (m/s) - every machine dents its own copy (the blow is sent, not the vertices)
    // (Rocket: the rocket (rocket.cpp): a[0] = stage (1 counting, 2 flying), a[1] = s left of the count / s of flight, a[2] = the flight's time warp; sent on the button and every 2 s after
    uint8_t  kind;
    uint32_t from;             // Fire: shooter. Hit: shooter. Death: the one who died. Leave: who left
    uint32_t to;               // Hit: victim. Death: killer
    float    a[3];             // Fire: origin. Hit: hit position
    float    b[3];             // Fire: direction
    float    v;                // Hit: damage
    uint32_t t;                // session clock (ms) when it happened; stamped by the sender
    uint16_t seq;              // per sender, counts up: duplicates and stale repeats are dropped
    // a car's crash spectacle (vk_engine/car_crashfx.cpp): to = crashfx::pack_to (car key, what, which, value); a/b = a wheel's
    // velocity and spin, a pane's crack place (u, v, seed); v = the pane gone (1) / the fire's age (s); b[0] = the fire spread
    static constexpr Kind CarFx = Kind(19);
    // WANTED (protocol 50, vk_engine/people/wanted_world.cpp): NpcFire - an armed NPC fired, the host tells everybody (to = its view,
    // a = where the shot leaves, b = its way, v = 1 it hit); Wanted - a player's stars (to = who, v = 0..5, b[0] = 1 the police search)
    static constexpr Kind NpcFire = Kind(20);
    static constexpr Kind Wanted = Kind(21);
    // BUSTED (protocol 59, vk_engine/people/custody_world.cpp, game/custody.h): the host's word - player `to` is arrested:
    // a[0] = where he wakes up (1 the station, 2 the prison), b[2] = his stars at the arrest.
    static constexpr Kind Custody = Kind(22);
    // A STRUCK CAR'S TILT (protocol 61, crashes round 6; engine/car_tilt_net.h pack / unpack): to = the NPC car's view, a = pitch, roll
    // (rad), lying (1 / 0), b = their rates (rad/s) - from the machine whose cage struck it, ten times a second until it settles
    static constexpr Kind CarTilt = Kind(23);
    // A CLIENT TALKS TO SOMEBODY (protocol 73, people/talk.cpp): to = the person's view, a = the player's eye, v = 1 held (told again every
    // 2 s: the host lets go after 6 without a word), 0 let go
    static constexpr Kind NpcHold = Kind(24);
};
#pragma pack(pop)
static_assert(sizeof(PackedState) == 50, "wire size of a player state");

// Could this event have come from an honest game? (net.cpp drops it otherwise, on every machine.)
// A NaN or huge value in a shot's origin or direction went into a normalize, a ray and a physics
// body on every machine; a NaN hit made the victim's health NaN (never hurt or killed again), a
// negative one healed, a huge one killed at any range.
constexpr float kMaxHitDamage = 100.0f;         // (a player's health is 0..100; one shot does kHitDamage)
constexpr int   kMaxEventsPerSecond = 120;      // (per client, at the host: the laser's top rate is 30 shots a second, each a Fire and maybe a Hit)
inline bool event_is_sane(const Event& e) {
    if (e.kind < 1 || e.kind > 24) return false;
    for (int k = 0; k < 3; ++k)
        if (!std::isfinite(e.a[k]) || !std::isfinite(e.b[k]) || std::abs(e.a[k]) > ((e.kind == Event::Fire || e.kind == Event::Hit) ? 1e8f : 2e6f) || std::abs(e.b[k]) > 2e6f) return false;
    if (!std::isfinite(e.v)) return false;
    if (e.kind == Event::Hit && !(e.v > 0.0f && e.v <= kMaxHitDamage)) return false;
    if (e.kind == Event::Fire && e.b[0] * e.b[0] + e.b[1] * e.b[1] + e.b[2] * e.b[2] < 1e-6f) return false;
    return true;
}

// An NPC car that became a players' car (Event::NpcCarTaken): which agent it was, the number it
// has from now on in every machine's list of cars, its kind and paint, and where it stands.
// (protocol 22: `agent` is any view number that is a car - the NPC world's agents, the commuters' cars
//  from npc::kMaxAgents, the ambulances' and the lorries' from npc::kMaxViews: under kMaxTakeView)
constexpr int kMaxTakeView = 2048;
constexpr int kNoTakeView = kMaxTakeView - 1;      // a car that was no view at all (the tow yard's: levels/city/code/tow_yard.cpp) - no view is hidden for it, no service has it
// The startup fleet, cars taken from traffic and impounds share the same
// byte-sized slot. Keep 0xff invalid. Ambient traffic has its own pool.
constexpr int kMaxCars = 255;
constexpr int kPlayerCarReserve = 8;
constexpr bool yard_has_room(size_t fleet) {
    return fleet < size_t(kMaxCars - kPlayerCarReserve);
}

struct NpcCarTaken {
    uint16_t agent = 0;
    uint8_t  car = 0, kind = 0, look = 0;
    float    p[3]{ 0, 0, 0 };
    float    yaw = 0;
    uint32_t taker = 0;                        // the player who gets in (0: nobody - told again for somebody who joined)
    uint8_t  paint = 0;                        // (protocol 36) kTakenPolice: decided by the one who numbers it, not looked up by each
};
enum : uint8_t { kTakenPolice = 1 };           // NpcCarTaken::paint: the military police's olive, matte
inline Event pack_taken(const NpcCarTaken& t) {
    Event e{};
    e.kind = Event::NpcCarTaken; e.from = t.taker;
    e.to = uint32_t(t.agent & 0xFFu) | (uint32_t(t.car) << 8) | (uint32_t(t.kind) << 16) | (uint32_t(t.look) << 24);
    e.a[0] = t.p[0]; e.a[1] = t.p[1]; e.a[2] = t.p[2]; e.b[0] = t.yaw; e.b[1] = float(t.agent >> 8); e.b[2] = float(t.paint);
    return e;
}
inline NpcCarTaken unpack_taken(const Event& e) {
    NpcCarTaken t;
    const float hi = std::clamp(e.b[1], 0.0f, 255.0f);
    t.agent = uint16_t(uint32_t(e.to & 0xFFu) | (uint32_t(hi) << 8)); t.car = uint8_t(e.to >> 8); t.kind = uint8_t(e.to >> 16); t.look = uint8_t(e.to >> 24);
    t.p[0] = e.a[0]; t.p[1] = e.a[1]; t.p[2] = e.a[2]; t.yaw = e.b[0]; t.taker = e.from;
    t.paint = uint8_t(std::clamp(e.b[2], 0.0f, 255.0f));
    return t;
}

// Whose clock (net.h world_take: "Multiplayer: whose settings"): a client takes the host's only while the host
// has one running; the host takes a client's request whole.
inline bool host_clock_taken(bool client, bool host_day_night) { return !client || host_day_night; }
// A client's request (a weather button pressed there): while the host has no running clock the client keeps
// its own - which is no business of the host's: the request carries the HOST's clock fields as last received
// (day and night, the day's length, the time), so the host's sun does not move and its clock is not switched
// on by a client's choice of weather. `W`: net.h WorldState (a template: the tests do without net.h).
template <typename W>
W world_request(W mine, const W& host_last, bool host_known) {
    if (host_known && !host_clock_taken(true, host_last.day_night != 0)) {
        mine.day_night = host_last.day_night; mine.day_len_min = host_last.day_len_min; mine.time_of_day = host_last.time_of_day;
    }
    return mine;
}

// ---------------------------------------------------------------------------------------------
// A CAR'S KEY (protocol 36; docs/ARCHITECTURE.md "A car is known by its key"). The players' cars are named on
// the wire by their number in jeep_all_, which each machine builds itself; when two lists differ (another
// build or set of assets, a car taken from the traffic while the machines were apart - its number then
// stands for another car on the host) a number alone drew the other player in a car of another model and
// colour. Every car state therefore carries the car's KEY, worked out the same way everywhere from what the
// car is: a car of the start-up list from its folder, file and paint and how many such came before it; a
// car taken from the traffic from its record (number, agent, kind, look, paint) - the host's record, so a
// car another machine made of a different record under the same number has another key. 0: no key.
inline uint16_t key_mix(uint32_t h) {
    h ^= h >> 16; h *= 0x7feb352du; h ^= h >> 15; h *= 0x846ca68bu; h ^= h >> 16;
    return uint16_t(h);
}
inline uint32_t key_fnv(const char* s, uint32_t h = 2166136261u) {
    for (; s && *s; ++s) { h ^= uint8_t(*s); h *= 16777619u; }
    return h;
}
// The start-up list's: folder + file, paint (to 1/1000), the how-many-th such car. Keys 0x0001 .. 0x7FFF.
inline uint16_t car_key_startup(const char* dir, const char* file, const float paint[3], int nth) {
    uint32_t h = key_fnv(file, key_fnv(dir));
    for (int i = 0; i < 3; ++i) { h ^= uint32_t(std::lround(double(paint[i]) * 1000.0)) + 0x9e3779b9u + (h << 6) + (h >> 2); }
    h ^= uint32_t(nth) * 0x85ebca6bu;
    const uint16_t k = uint16_t(key_mix(h) & 0x7FFFu);
    return k ? k : 1;
}
// The nth car (from 1) of the start-up list with the same key as one before it: another key of the same range.
inline uint16_t car_key_nth(uint16_t base, int nth) {
    if (nth <= 0) return base;
    const uint16_t k = uint16_t(key_mix(uint32_t(base) * 0x9e3779b1u + uint32_t(nth)) & 0x7FFFu);
    return k ? k : 1;
}
// A car taken from the traffic: its record. Keys 0x8000 .. 0xFFFF.
inline uint16_t car_key_taken(const NpcCarTaken& t) {
    const uint32_t h = (uint32_t(t.car) << 24) ^ (uint32_t(t.agent) << 8) ^ (uint32_t(t.kind) * 0x9e3779b1u) ^ (uint32_t(t.look) * 0x85ebca6bu) ^ (uint32_t(t.paint) * 0xc2b2ae35u);
    return uint16_t(0x8000u | (key_mix(h) & 0x7FFFu));
}
// Allocation and replay both visit slots in order. Resolve clashes in the
// taken-car key range against earlier slots only, so a replay gets the same
// key even when later cars have already arrived.
template <typename KeyOf>
uint16_t taken_slot_key(const NpcCarTaken& t, KeyOf&& key_of) {
    uint16_t key = car_key_taken(t);
    for (int i = 0; i < t.car; ++i) {
        if (key_of(i) != key) continue;
        key = uint16_t(0x8000u | (uint32_t(key) + 1u));
        i = -1;
    }
    return key;
}

// Two bits for the held item, six for a one-based slot hint. Larger
// slots travel by ride_key alone. A missing hint must never wrap to a car.
constexpr uint8_t held_and_ride(int held, int slot) {
    const int hint = slot >= 0 && slot < 63 ? slot + 1 : 0;
    return uint8_t((held & 3) | (hint << 2));
}

// Which car of this machine's list a state with `key` and the sender's number `hint` is about: the car of that
// number when it has that key (or the state has none); else the one that has the key; -1: none here - the state
// is left alone rather than drawn on another car. `key_of(i)` gives car i's key, i < n.
template <typename KeyOf>
int car_index_for(uint16_t key, int hint, int n, KeyOf&& key_of) {
    if (hint >= 0 && hint < n && (key == 0 || key_of(hint) == key)) return hint;
    if (key == 0) return -1;
    for (int i = 0; i < n; ++i) if (key_of(i) == key) return i;
    return -1;
}
inline bool taken_is_sane(const NpcCarTaken& t, int max_cars) {
    for (float f : { t.p[0], t.p[1], t.p[2], t.yaw }) if (!std::isfinite(f) || std::abs(f) > 2.0e6f) return false;
    return int(t.car) < max_cars && (t.kind < npc::kCarKinds || int(t.kind) == npc::kRoller) && int(t.agent) < kMaxTakeView;      // (every kind of car on the road; npc/car_kinds.h)
}

// The aim point's distance in a byte: 0 = not known, 1..255 = 0.3 m .. 1.5 km in even steps of its logarithm (3.4 % each).
inline constexpr float kAimDistMin = 0.3f, kAimDistMax = 1500.0f;
inline uint8_t pack_aim_dist(float m) {
    if (!(m > 0.0f)) return 0;
    const float u = std::log(std::clamp(m, kAimDistMin, kAimDistMax) / kAimDistMin) / std::log(kAimDistMax / kAimDistMin);
    return uint8_t(1 + std::lround(u * 254.0f));
}
inline float unpack_aim_dist(uint8_t b) {
    return b == 0 ? 0.0f : kAimDistMin * std::exp(float(b - 1) / 254.0f * std::log(kAimDistMax / kAimDistMin));
}

constexpr uint8_t kWingTag = 0x20;
inline bool can_show_wing(const PlayerState& s) {
    return s.health && !s.ride_key && !(s.weapon >> 2) && !(s.seat & 0x80u) &&
           !(s.flags & (kFlagGround | kFlagSwim | kFlagSleep));
}

inline PackedState pack_state(const PlayerState& s) {
    constexpr float kTwoPi = 6.28318530718f, kHalfPi = 1.57079632679f;
    PackedState o{};
    o.p[0] = s.px; o.p[1] = s.py; o.p[2] = s.pz;
    o.v[0] = s.vx; o.v[1] = s.vy; o.v[2] = s.vz;
    float y = std::fmod(s.yaw, kTwoPi);
    if (y < 0.0f) y += kTwoPi;
    o.yaw = uint16_t(uint32_t(std::lround(y / kTwoPi * 65536.0f)) & 0xFFFFu);
    o.pitch = int16_t(std::lround(std::clamp(s.pitch / kHalfPi, -1.0f, 1.0f) * 32767.0f));
    o.crouch = uint8_t(std::lround(std::clamp(s.crouch, 0.0f, 1.0f) * 255.0f));
    o.fine_x = s.fine_x; o.fine_z = s.fine_z;
    o.flags = s.flags; o.health = s.health; o.weapon = s.weapon; o.move = s.move; o.shot_seq = s.shot_seq; o.lean = s.lean;
    o.ride_key = s.ride_key;
    o.body = uint8_t((s.pistol && (s.weapon & 3u) == 2 ? 0x80u : 0u) | (s.body & 0x0Fu) | ((std::min<uint8_t>(s.outfit, 7) & 7u) << 4));
    if (s.wing.active && can_show_wing(s)) {
        const auto& w = s.wing;
        auto unit = [](float x) { return uint8_t(std::lround(255.f * std::clamp(x,0.f,1.f))); };
        auto angle = [](float x) { return uint8_t(128 + std::lround(127.f * std::clamp(x,-1.f,1.f))); };
        o.seat = uint8_t(kWingTag | std::lround(31.f * std::clamp(w.lines,0.f,1.f)));
        o.seat_t = unit(w.fill);
        o.seat_off[0] = int8_t(angle(w.bank) - 128);
        o.seat_off[1] = int8_t(unit(w.left) >> 1);
        o.seat_off[2] = int8_t(unit(w.right) >> 1);
        o.seat_yaw = unit(w.front);
        o.aim_dist = angle(w.pitch);
        o.wish_yaw = angle(w.swing);
        o.wish_push = angle(w.lean);
        return o;
    }
    o.seat = s.seat;
    if (s.seat & 0x80u) {
        o.seat_t = uint8_t(std::lround(std::clamp(s.seat_t, 0.0f, 1.0f) * 255.0f));
        const float off[3] = { s.seat_x - s.px, s.seat_y - s.py, s.seat_z - s.pz };
        for (int k = 0; k < 3; ++k) o.seat_off[k] = int8_t(std::lround(std::clamp(off[k] / 0.02f, -127.0f, 127.0f)));
        float sy = std::fmod(s.seat_yaw, kTwoPi);
        if (sy < 0.0f) sy += kTwoPi;
        o.seat_yaw = uint8_t(uint32_t(std::lround(sy / kTwoPi * 256.0f)) & 0xFFu);
    } else o.seat_t = s.dance;
    o.aim_dist = pack_aim_dist(s.aim_dist);
    {
        float wy = std::fmod(s.wish_yaw, kTwoPi);
        if (wy < 0.0f) wy += kTwoPi;
        o.wish_yaw = uint8_t(uint32_t(std::lround(wy / kTwoPi * 256.0f)) & 0xFFu);
        const float push = std::clamp(s.wish_push, 0.0f, 1.0f);
        o.wish_push = push > 0.0f ? uint8_t(std::max(1L, std::lround(push * 255.0f))) : uint8_t(0);
    }
    return o;
}

inline PlayerState unpack_state(const PackedState& p) {
    constexpr float kTwoPi = 6.28318530718f, kHalfPi = 1.57079632679f;
    PlayerState s;
    s.px = p.p[0]; s.py = p.p[1]; s.pz = p.p[2];
    s.vx = p.v[0]; s.vy = p.v[1]; s.vz = p.v[2];
    s.yaw = float(p.yaw) / 65536.0f * kTwoPi;
    s.pitch = float(p.pitch) / 32767.0f * kHalfPi;
    s.crouch = float(p.crouch) / 255.0f;
    s.fine_x = p.fine_x; s.fine_z = p.fine_z;
    s.flags = p.flags; s.health = p.health; s.weapon = p.weapon; s.move = p.move; s.shot_seq = p.shot_seq; s.lean = p.lean;
    s.ride_key = p.ride_key;
    s.body = (p.body & 0x0Fu) <= 2 ? uint8_t(p.body & 0x0Fu) : uint8_t(0);
    s.pistol = (p.body & 0x80u) && (p.weapon & 3u) == 2;
    s.outfit = uint8_t((p.body >> 4) & 7u);
    if ((p.seat & 0xe0u) == kWingTag) {
        if (can_show_wing(s)) {
            auto& w = s.wing;
            w.active = true;
            w.lines = float(p.seat & 31u) / 31.f;
            w.fill = float(p.seat_t) / 255.f;
            w.bank = float(p.seat_off[0]) / 127.f;
            w.left = std::max(0.f,float(p.seat_off[1]) / 127.f);
            w.right = std::max(0.f,float(p.seat_off[2]) / 127.f);
            w.front = float(p.seat_yaw) / 255.f;
            w.pitch = (float(p.aim_dist) - 128.f) / 127.f;
            w.swing = (float(p.wish_yaw) - 128.f) / 127.f;
            w.lean = (float(p.wish_push) - 128.f) / 127.f;
        }
        return s;
    }
    s.seat = uint8_t(p.seat & 0xC3u);
    if (s.seat & 0x80u) {
        s.seat_t = float(p.seat_t) / 255.0f;
        s.seat_x = s.px + float(p.seat_off[0]) * 0.02f; s.seat_y = s.py + float(p.seat_off[1]) * 0.02f; s.seat_z = s.pz + float(p.seat_off[2]) * 0.02f;
        s.seat_yaw = float(p.seat_yaw) / 256.0f * kTwoPi;
    } else s.dance = p.seat_t;
    s.aim_dist = unpack_aim_dist(p.aim_dist);
    s.wish_yaw = float(p.wish_yaw) / 256.0f * kTwoPi;
    s.wish_push = float(p.wish_push) / 255.0f;
    return s;
}

// Values that are not finite or absurd never reach the game (a damaged or hostile packet).
inline bool state_is_sane(const PlayerState& s) {
    if (s.wing.active) {
        const auto& w = s.wing;
        for (float x : {w.lines,w.fill,w.left,w.right,w.front})
            if (!(x >= 0.f && x <= 1.f)) return false;
        for (float x : {w.bank,w.pitch,w.lean,w.swing})
            if (!(std::abs(x) <= 1.f)) return false;
    }
    for (float f : { s.px, s.py, s.pz, s.vx, s.vy, s.vz, s.yaw, s.pitch, s.crouch, s.seat_t, s.seat_x, s.seat_y, s.seat_z, s.seat_yaw, s.aim_dist, s.wish_yaw, s.wish_push })
        if (!std::isfinite(f)) return false;
    return std::abs(s.px) < 2.01e7f && std::abs(s.py) < 1.0e8f && std::abs(s.pz) < 2.01e7f && s.health <= 100;
}

inline float lerp_angle(float a, float b, float t) {
    float d = std::fmod(b - a, 6.2831853f);
    if (d > 3.14159265f) d -= 6.2831853f;
    if (d < -3.14159265f) d += 6.2831853f;
    return a + d * t;
}

// Preserve the sub-metre part across prediction as well as transmission.
// At planetary distances a float alone can round a walking step to zero.
inline void set_horizontal(PlayerState& s, double x, double z) {
    s.px=float(x); s.pz=float(z);
    s.fine_x=int8_t(std::clamp(std::round((x-s.px)*100.),-127.,127.));
    s.fine_z=int8_t(std::clamp(std::round((z-s.pz)*100.),-127.,127.));
}
inline double exact_x(const PlayerState& s) { return s.px + .01*s.fine_x; }
inline double exact_z(const PlayerState& s) { return s.pz + .01*s.fine_z; }
inline void advance_position(PlayerState& s, float dt) {
    set_horizontal(s,exact_x(s)+s.vx*dt,exact_z(s)+s.vz*dt);
    s.py+=s.vy*dt;
}

inline PlayerState mix_state(const PlayerState& a, const PlayerState& b, float t) {
    PlayerState o = t < 0.5f ? a : b;          // flags, health, weapon, keys, shot counter: the nearer one
    set_horizontal(o,exact_x(a)+(exact_x(b)-exact_x(a))*t,exact_z(a)+(exact_z(b)-exact_z(a))*t);
    o.py = a.py + (b.py - a.py) * t;
    o.vx = a.vx + (b.vx - a.vx) * t; o.vy = a.vy + (b.vy - a.vy) * t; o.vz = a.vz + (b.vz - a.vz) * t;
    o.yaw = lerp_angle(a.yaw, b.yaw, t);
    o.pitch = a.pitch + (b.pitch - a.pitch) * t;
    o.crouch = a.crouch + (b.crouch - a.crouch) * t;
    if (a.wing.active && b.wing.active) {
        using W = PlayerState::Wing;
        for (auto field : {&W::lines,&W::fill,&W::left,&W::right,&W::front,&W::bank,&W::pitch,&W::lean,&W::swing})
            o.wing.*field = a.wing.*field + (b.wing.*field - a.wing.*field) * t;
    }
    if (a.aim_dist > 0.0f && b.aim_dist > 0.0f) o.aim_dist = a.aim_dist + (b.aim_dist - a.aim_dist) * t;
    // a shot or a jump between the two states is not lost by taking the older one
    o.shot_seq = int16_t(uint16_t(b.shot_seq - a.shot_seq)) > 0 && t > 0.0f ? b.shot_seq : o.shot_seq;
    // (on a seat in both, sitting down or getting up in both: how far he is between them, the seat's point as one)
    if ((a.seat & 0x80u) && (b.seat & 0x80u) && ((a.seat ^ b.seat) & 0x40u) == 0) {
        o.seat_t = a.seat_t + (b.seat_t - a.seat_t) * t;
        o.seat_x = a.seat_x + (b.seat_x - a.seat_x) * t; o.seat_y = a.seat_y + (b.seat_y - a.seat_y) * t; o.seat_z = a.seat_z + (b.seat_z - a.seat_z) * t;
    }
    return o;
}

// ---- SHOWN AT THE PRESENT (2026-12-05): what a remote car (CarBuffer::present) and a remote player on foot
// (SnapBuffer::present) share - docs/ARCHITECTURE.md "Remote cars: where they really are". ----
// The moment to show: the session's now, later by as much as the sender's stamps come in AHEAD of our clock
// (`floor_ms` < 0: the least age a state had on arrival, rising at 1 % of the time that passes so a better
// clock estimate is followed); that lead moves at 5 % of the time, never in a jump.
struct PresentClock {
    double floor_ms = 0.0;      // the least (now - stamp) at arrival, rising at 1 % of the time: the quickest way here + the clocks' difference
    bool   floor_ok = false;
    double lead_now = 0.0;      // how far past the session's now it is shown (the sender's clock ahead of ours)
    bool   lead_ok = false;
    void arrived(double age_ms) {
        if (age_ms < -2000.0) return;      // (no clock behind it yet: two seconds early is no LAN)
        if (!floor_ok || age_ms < floor_ms) { floor_ms = age_ms; floor_ok = true; }
    }
    double at(double now, double passed) {
        if (floor_ok) floor_ms += 0.01 * passed;
        const double want = floor_ok ? std::max(0.0, -floor_ms) : 0.0;
        if (!lead_ok) { lead_now = want; lead_ok = true; }
        else { const double step = 0.05 * passed; lead_now += std::clamp(want - lead_now, -step, step); }
        return now + lead_now;
    }
    void forget() { floor_ok = false; lead_ok = false; }
};
// What a new state corrects of where it was carried on to fades with time constant `tau` instead of jumping;
// more than `snap_m` (or a teleport) is taken at once.
struct SmoothCorrection {
    float corr[3]{ 0, 0, 0 };   // what is left of a correction: shown - sampled (m)
    float shown_p[3]{ 0, 0, 0 }, shown_v[3]{ 0, 0, 0 };
    bool  shown_ok = false;
    void apply(float p[3], const float v[3], float dt, bool jump, float tau, float snap_m) {
        if (shown_ok && !jump && dt > 0.0f) {
            float c[3], m2 = 0.0f;
            for (int k = 0; k < 3; ++k) { c[k] = shown_p[k] + shown_v[k] * dt - p[k]; m2 += c[k] * c[k]; }
            const float keep = m2 > snap_m * snap_m ? 0.0f : std::exp(-dt / tau);
            for (int k = 0; k < 3; ++k) corr[k] = c[k] * keep;
        } else {
            for (float& c : corr) c = 0.0f;
        }
        for (int k = 0; k < 3; ++k) { p[k] += corr[k]; shown_p[k] = p[k]; shown_v[k] = v[k]; }
        shown_ok = true;
    }
    void forget() { shown_ok = false; for (float& c : corr) c = 0.0f; }
};

// The states received from one player, in time order.
struct Snap { uint32_t t; PlayerState s; };
struct SnapBuffer {
    std::deque<Snap> snaps;
    uint32_t dropped = 0;                      // late, duplicated or insane states thrown away
    float    lag_ms = 0.0f;                    // how old states are when they arrive (rises at once, falls slowly)
    PresentClock     clock;                    // (present: 2026-12-05)
    SmoothCorrection smooth;
    float origin_x=0, origin_z=0;
    static constexpr float kWalkSmoothS = 0.08f;   // a correction fades with this time constant (a walker turns and stops at once)
    static constexpr float kWalkSnapM = 2.0f;      // ... unless it is larger: then it is taken at once

    // How far in the past this player is shown: far enough that two states normally lie on
    // either side of the moment (so it is interpolated, not guessed), on a slow link too.
    uint32_t delay_ms() const {
        return std::clamp(uint32_t(lag_ms) + 50u, kInterpDelayMs, kMaxInterpDelayMs);
    }

    // `now`: the session clock at arrival. false: not stored (out of order, duplicate, or not sane).
    bool add(uint32_t t, const PlayerState& s, uint32_t now) {
        if (!state_is_sane(s)) { ++dropped; return false; }
        {
            const float lag = float(std::min(now > t ? now - t : 0u, 2000u));
            lag_ms = lag > lag_ms ? lag : lag_ms + (lag - lag_ms) * 0.01f;
        }
        if (!snaps.empty()) {
            const uint32_t last = snaps.back().t;
            if (t <= last) {
                if (last - t < 5000u) { ++dropped; return false; }      // duplicate or out of order
                snaps.clear();                                          // the clock restarted (new host)
            }
        }
        snaps.push_back({ t, s });
        // (2026-12-05 late: ON THE GROUND THE HEIGHT MOVES WITHOUT A VERTICAL VELOCITY. The walker's controller keeps its
        //  velocity level and puts the body on the ground under it, so a player running up or down a slope sends vy = 0
        //  while its height changes 5 m a second on a steep one - carried on and smoothed with vy = 0 the body was shown
        //  0.3 - 0.6 m below its place going up, above it going down ("a steady 0.36 m", both before and after the
        //  present). Two grounded states in a row: the vertical velocity is the one their heights say.)
        if (snaps.size() >= 2) {
            const Snap& a = snaps[snaps.size() - 2];
            Snap& b = snaps.back();
            const uint32_t gap = b.t - a.t;
            if ((a.s.flags & kFlagGround) && (b.s.flags & kFlagGround) && !(b.s.flags & kFlagTeleport) && gap > 0 && gap <= 200u)
                b.s.vy = (b.s.py - a.s.py) / (float(gap) * 0.001f);
        }
        while (snaps.size() > 64) snaps.pop_front();
        clock.arrived(double(now) - double(t));
        return true;
    }

    struct Sample { PlayerState s; bool teleported = false; bool extrapolated = false; bool valid = false; };
    // SHOWN WHERE THE PLAYER IS NOW (2026-12-05; the owner's list: "players on foot: show them at the present
    // too"). A player was drawn delay_ms() (100 ms and more) in the past: 0.7 m behind at a sprint, more when
    // the lag rose. Now as a car (CarBuffer::present): the newest state carried on along its velocity for the
    // time it took to come, and a new state's correction fades over kWalkSmoothS. `now`: the session's time
    // (ms) of this frame; `passed_ms`: since the last call; rt_out: the time it is shown at.
    Sample present(double now, double passed_ms, double* rt_out = nullptr) {
        const double passed = std::clamp(passed_ms, 0.0, 200.0);
        const double rt = clock.at(now, passed);
        if (rt_out) *rt_out = rt;
        const double rt_c = std::max(0.0, rt);
        Sample o = sample(uint32_t(rt_c));
        if (!o.valid) { smooth.forget(); return o; }
        if (o.extrapolated && (o.s.vx != 0.0f || o.s.vy != 0.0f || o.s.vz != 0.0f)) {      // (the part of a millisecond the session clock is past)
            const float fr = float(rt_c - std::floor(rt_c)) * 0.001f;
            advance_position(o.s,fr);
        }
        // Smooth a local displacement. Move the previous sample into
        // this same frame before comparing it with the new one.
        if (smooth.shown_ok) {
            smooth.shown_p[0]+=origin_x-o.s.px;
            smooth.shown_p[2]+=origin_z-o.s.pz;
        }
        origin_x=o.s.px; origin_z=o.s.pz;
        float p[3] = { .01f*o.s.fine_x, o.s.py, .01f*o.s.fine_z };
        const float v[3] = { o.s.vx, o.s.vy, o.s.vz };
        smooth.apply(p, v, float(passed) * 0.001f, o.teleported, kWalkSmoothS, kWalkSnapM);
        set_horizontal(o.s,double(origin_x)+p[0],double(origin_z)+p[2]); o.s.py=p[1];
        return o;
    }
    // The player at session time `rt`. Between two states: interpolated (or the later one, flagged,
    // if they are a teleport apart). Past the newest: along its velocity for kMaxExtrapolateMs at
    // most, then standing where that leads - a stall does not send the player off into the distance.
    Sample sample(uint32_t rt) const {
        Sample o;
        if (snaps.empty()) return o;
        o.valid = true;
        if (rt <= snaps.front().t) { o.s = snaps.front().s; return o; }
        if (rt >= snaps.back().t) {
            const float dt = float(std::min(rt - snaps.back().t, kMaxExtrapolateMs)) * 0.001f;
            o.s = snaps.back().s;
            advance_position(o.s,dt);
            o.extrapolated = rt > snaps.back().t;
            if (rt - snaps.back().t > kMaxExtrapolateMs) { o.s.vx = o.s.vy = o.s.vz = 0.0f; o.s.move = 0; }
            return o;
        }
        for (size_t i = snaps.size() - 1; i > 0; --i) {
            if (snaps[i - 1].t > rt) continue;
            const Snap& a = snaps[i - 1];
            const Snap& b = snaps[i];
            const float dx = b.s.px - a.s.px, dy = b.s.py - a.s.py, dz = b.s.pz - a.s.pz;
            const float gap = float(b.t - a.t) * 0.001f;
            const float sp = std::sqrt(b.s.vx * b.s.vx + b.s.vy * b.s.vy + b.s.vz * b.s.vz);
            // further apart than the movement between them explains: a teleport / respawn, no slide
            const float allow = kTeleportDistance + 1.5f * sp * gap;
            if ((b.s.flags & kFlagTeleport) || dx * dx + dy * dy + dz * dz > allow * allow) { o.s = b.s; o.teleported = true; return o; }
            o.s = mix_state(a.s, b.s, float(rt - a.t) / float(std::max<uint32_t>(b.t - a.t, 1u)));
            return o;
        }
        o.s = snaps.back().s;
        return o;
    }
};

// Action events from the network: each (sender, kind) stream is de-duplicated by its sequence
// number, and events are handed to the game when the delayed picture reaches the moment they
// happened - so a remote muzzle flash and recoil coincide with the pose that fired.
class EventGate {
public:
    // false: a duplicate or an older repeat, dropped.
    bool push(const Event& e) {
        if (e.kind == Event::Fire || e.kind == Event::Airstrike) {
            for (Last& l : last_) {
                if (l.from != e.from || l.kind != e.kind) continue;
                if (int16_t(uint16_t(e.seq - l.seq)) <= 0) { ++duplicates; return false; }
                l.seq = e.seq;
                queue_.push_back(e);
                return true;
            }
            last_.push_back({ e.from, e.kind, e.seq });
        }
        queue_.push_back(e);
        return true;
    }
    // Events whose time has come at render time `rt` (session ms). Only shots wait for the
    // picture; hits, deaths and leaves are gameplay and pass at once. Nothing waits longer than
    // `max_hold_ms` (clocks that disagree must not hold an event back).
    // `rt_of(sender id)`: the session time that sender is shown at.
    template <typename RtOf>
    void release(RtOf&& rt_of, std::vector<Event>& out, uint32_t max_hold_ms = kMaxInterpDelayMs + 100) {
        size_t keep = 0;
        for (size_t i = 0; i < queue_.size(); ++i) {
            const Event& e = queue_[i];
            const bool timed = e.kind == Event::Fire;
            const uint32_t rt = timed ? uint32_t(rt_of(e.from)) : 0u;
            const bool due = !timed || e.t <= rt || e.t - rt > max_hold_ms;
            if (due) out.push_back(e);
            else queue_[keep++] = e;
        }
        queue_.resize(keep);
    }
    void forget(uint32_t from) {
        std::erase_if(queue_, [from](const Event& e) { return e.from == from && e.kind == Event::Fire; });
        last_.erase(std::remove_if(last_.begin(), last_.end(), [&](const Last& l) { return l.from == from; }), last_.end());
    }
    void clear() { queue_.clear(); last_.clear(); }
    size_t   waiting() const { return queue_.size(); }
    uint32_t duplicates = 0;

private:
    struct Last { uint32_t from; uint8_t kind; uint16_t seq; };
    std::vector<Last>  last_;
    std::vector<Event> queue_;
};

// ---------------------------------------------------------------------------------------------
// Cars. A car is simulated on ONE machine: its driver's (and, once the driver has got out,
// still theirs, until somebody else gets in). That machine sends where the car is; everybody
// else draws it from those states, a moment in the past, as they draw the players. Nothing is
// predicted and nothing is corrected: the driver's own car answers at once, and what others
// see is what happened.
//
// A car is named by its number in the list every machine builds the same way at start-up.
struct CarState {
    uint8_t car = 0;
    uint8_t flags = 0;                         // kCar*
    float p[3]{ 0, 0, 0 };                     // the body's origin
    float q[4]{ 0, 0, 0, 1 };                  // ... and how it is turned (x y z w)
    float v[3]{ 0, 0, 0 }, w[3]{ 0, 0, 0 };    // moving and turning (world; m/s, rad/s)
    float steer = 0;                           // the front wheels' angle (rad)
    float susp[4]{ 0, 0, 0, 0 };               // each wheel: how far above its place at rest (m)
    float spin[4]{ 0, 0, 0, 0 };               // each wheel: how fast it turns (rad/s)
    uint8_t extra = 0;                         // (protocol 22) the vehicle's own work: bit 0 an ambulance's siren and light bar, bits 1..4 a tipper's body up (0..15), 5..7 its load (0..7)
    uint16_t key = 0;                          // (protocol 36) which car this is: car_key_startup / car_key_taken (0: none)
};
// kCarDriven: the sender sits at its wheel (otherwise it stands, or rolls on, where it was left).
// Bits 4..7: wheel 0..3 touches the ground.
enum : uint8_t { kCarDriven = 1, kCarLights = 2, kCarBrake = 4, kCarTeleport = 8, kCarContact0 = 16 };

#pragma pack(push, 1)
struct PackedCar {
    uint8_t  car, flags;
    float    p[3];
    int16_t  q[4];             // x 32767
    int16_t  v[3];             // cm/s (+-327 m/s)
    int16_t  w[3];             // mrad/s
    int8_t   steer;            // 1/100 rad
    int8_t   susp[4];          // 4 mm
    int16_t  spin[4];          // 1/100 rad/s (+-327: a 0.35 m wheel at 400 km/h)
    uint8_t  extra;            // CarState::extra
    uint16_t key;              // CarState::key
};
#pragma pack(pop)
static_assert(sizeof(PackedCar) == 50, "wire size of a car state");

inline PackedCar pack_car(const CarState& s) {
    auto i16 = [](float f, float k) { return int16_t(std::lround(std::clamp(f * k, -32767.0f, 32767.0f))); };
    auto i8 = [](float f, float k) { return int8_t(std::lround(std::clamp(f * k, -127.0f, 127.0f))); };
    PackedCar o{};
    o.car = s.car; o.flags = s.flags;
    for (int i = 0; i < 3; ++i) { o.p[i] = s.p[i]; o.v[i] = i16(s.v[i], 100.0f); o.w[i] = i16(s.w[i], 1000.0f); }
    for (int i = 0; i < 4; ++i) { o.q[i] = i16(s.q[i], 32767.0f); o.susp[i] = i8(s.susp[i], 250.0f); o.spin[i] = i16(s.spin[i], 100.0f); }
    o.steer = i8(s.steer, 100.0f);
    o.extra = s.extra;
    o.key = s.key;
    return o;
}

inline CarState unpack_car(const PackedCar& p) {
    CarState s;
    s.car = p.car; s.flags = p.flags;
    for (int i = 0; i < 3; ++i) { s.p[i] = p.p[i]; s.v[i] = float(p.v[i]) / 100.0f; s.w[i] = float(p.w[i]) / 1000.0f; }
    float n = 0.0f;
    for (int i = 0; i < 4; ++i) { s.q[i] = float(p.q[i]) / 32767.0f; n += s.q[i] * s.q[i]; s.susp[i] = float(p.susp[i]) / 250.0f; s.spin[i] = float(p.spin[i]) / 100.0f; }
    n = std::sqrt(n);
    if (n > 0.5f) { for (float& f : s.q) f /= n; } else { s.q[0] = s.q[1] = s.q[2] = 0.0f; s.q[3] = 1.0f; }
    s.steer = float(p.steer) / 100.0f;
    s.extra = p.extra;
    s.key = p.key;
    return s;
}

// ---------------------------------------------------------------------------------------------
// THE AIRCRAFT PLAYERS FLY (vk_engine/pilot.cpp). As a car: flown on ONE machine - its pilot's, and still
// theirs after they have got out, until somebody else boards it - which sends where it is, 30 times a
// second in the air, once a second standing; everybody else draws it from those. Named by its number
// (the stand it was made on: the same on every machine).
constexpr int kMaxPlanes = aircraft::kCount;
constexpr int kBoatFirst = 64, kMaxBoats = 6;      // (the speedboats' states go as aircraft with these numbers: engine/speedboat.h kCount)
struct PlaneState {
    uint8_t plane = 0;
    uint8_t flags = 0;                         // kPlane*
    float p[3]{ 0, 0, 0 };
    float fwd[3]{ 0, 0, 1 }, up[3]{ 0, 1, 0 };
    float v[3]{ 0, 0, 0 };
    float throttle = 0;                        // 0 .. 1 (the afterburner: a flag)
};
enum : uint8_t { kPlanePiloted = 1, kPlaneGearDown = 2, kPlaneCrashed = 4, kPlaneAfterburner = 8, kPlaneOnGround = 16 };
#pragma pack(push, 1)
struct PackedPlane {
    uint8_t  plane, flags;
    float    p[3];
    int16_t  fwd[3], up[3];    // x 32767
    int16_t  v[3];             // dm/s (+-3276 m/s)
    uint8_t  throttle;         // x 255
};
#pragma pack(pop)
static_assert(sizeof(PackedPlane) == 33, "wire size of an aircraft's state");
inline PackedPlane pack_plane(const PlaneState& s) {
    auto i16 = [](float f, float k) { return int16_t(std::lround(std::clamp(f * k, -32767.0f, 32767.0f))); };
    PackedPlane o{};
    o.plane = s.plane; o.flags = s.flags;
    for (int i = 0; i < 3; ++i) { o.p[i] = s.p[i]; o.fwd[i] = i16(s.fwd[i], 32767.0f); o.up[i] = i16(s.up[i], 32767.0f); o.v[i] = i16(s.v[i], 10.0f); }
    o.throttle = uint8_t(std::lround(std::clamp(s.throttle, 0.0f, 1.0f) * 255.0f));
    return o;
}
inline PlaneState unpack_plane(const PackedPlane& p) {
    PlaneState s;
    s.plane = p.plane; s.flags = p.flags;
    for (int i = 0; i < 3; ++i) { s.p[i] = p.p[i]; s.fwd[i] = float(p.fwd[i]) / 32767.0f; s.up[i] = float(p.up[i]) / 32767.0f; s.v[i] = float(p.v[i]) / 10.0f; }
    s.throttle = float(p.throttle) / 255.0f;
    return s;
}
inline bool plane_is_sane(const PlaneState& s) {
    for (int i = 0; i < 3; ++i) {
        if (!std::isfinite(s.p[i]) || std::abs(s.p[i]) > 2.0e6f) return false;
    }
    const float lf = s.fwd[0] * s.fwd[0] + s.fwd[1] * s.fwd[1] + s.fwd[2] * s.fwd[2];
    const float lu = s.up[0] * s.up[0] + s.up[1] * s.up[1] + s.up[2] * s.up[2];
    return (s.plane < kMaxPlanes || (s.plane >= kBoatFirst && s.plane < kBoatFirst + kMaxBoats)) && lf > 0.5f && lf < 1.5f && lu > 0.5f && lu < 1.5f;
}

inline bool car_is_sane(const CarState& s) {
    for (float f : { s.p[0], s.p[1], s.p[2] })
        if (!std::isfinite(f) || std::abs(f) > 2.0e6f) return false;
    return s.car < kMaxCars;
}

// Between two states `gap` seconds apart. With a gap the place follows the curve that leaves a
// with a's velocity and arrives at b with b's (a straight line between states 33 ms apart shows
// as a car going round a bend in short straight pieces); gap 0: a straight line. The turn goes
// the short way.
inline CarState mix_car(const CarState& a, const CarState& b, float t, float gap) {
    CarState o = t < 0.5f ? a : b;
    const float t2 = t * t, t3 = t2 * t;
    const float h00 = 2.0f * t3 - 3.0f * t2 + 1.0f, h10 = t3 - 2.0f * t2 + t, h01 = -2.0f * t3 + 3.0f * t2, h11 = t3 - t2;
    for (int i = 0; i < 3; ++i) {
        o.p[i] = gap > 0.0f ? h00 * a.p[i] + h10 * gap * a.v[i] + h01 * b.p[i] + h11 * gap * b.v[i]
                            : a.p[i] + (b.p[i] - a.p[i]) * t;
        o.v[i] = a.v[i] + (b.v[i] - a.v[i]) * t;
        o.w[i] = a.w[i] + (b.w[i] - a.w[i]) * t;
    }
    float d = 0.0f, n = 0.0f;
    for (int i = 0; i < 4; ++i) d += a.q[i] * b.q[i];
    for (int i = 0; i < 4; ++i) { o.q[i] = a.q[i] * (1.0f - t) + (d < 0.0f ? -b.q[i] : b.q[i]) * t; n += o.q[i] * o.q[i]; }
    n = std::sqrt(std::max(n, 1e-12f));
    for (float& f : o.q) f /= n;
    o.steer = a.steer + (b.steer - a.steer) * t;
    for (int i = 0; i < 4; ++i) { o.susp[i] = a.susp[i] + (b.susp[i] - a.susp[i]) * t; o.spin[i] = a.spin[i] + (b.spin[i] - a.spin[i]) * t; }
    return o;
}

// The host's clock as a client knows it: host time - local time, from the time stamps of the
// host's snapshots. A stamp is only ever seen LATE (the network, and the frame in which the
// packet is noticed), never early - so each sample is the true offset or less, and the
// largest of the last few seconds is the best there is. The estimate moves toward that at a
// limited rate (half a millisecond a second): everything a client stamps and everything it
// draws from others' stamps runs on this clock, and a clock that follows every sample's
// noise moves a fast car back and forth on the other screens.
struct ClockOffset {
    double value = 0.0;
    bool   valid = false;
    void reset() { valid = false; n_ = 0; }
    // `sample`: host stamp + half the round trip - local time at arrival (ms). `dt_ms`: since the last one.
    void add(double sample, double dt_ms) {
        ring_[n_++ % kWindow] = sample;
        double best = -1e300;
        for (int i = 0; i < std::min(n_, kWindow); ++i) best = std::max(best, ring_[i]);
        if (!valid || std::abs(best - value) > 250.0) { value = best; valid = true; return; }
        // (2026-12-05: more than a frame's noise off - the first sample came in a long frame at the join - is
        //  closed at 20 ms a second, not half a millisecond: 100 ms off took 200 s, a car at 30 m/s shown 3 m
        //  out all that time. 2 % faster or slower for a few seconds is not seen.)
        const double rate = std::abs(best - value) > 20.0 ? 0.02 : 0.0005;
        const double step = rate * std::clamp(dt_ms, 0.0, 200.0);
        value += std::clamp(best - value, -step, step);
    }
private:
    static constexpr int kWindow = 180;        // 3 s of snapshots
    double ring_[kWindow]{};
    int    n_ = 0;
};

// Increase send rate only for drivers whose paths may converge soon.
// The transmitted pose is still sampled at a fixed physics tick.
inline bool approaching_driver(float dx,float dz,float vx,float vz) {
    const float speed2=vx*vx+vz*vz;
    const float closing=-(dx*vx+dz*vz);
    if (speed2<1.f || closing<=0) return false;
    const float t=std::min(1.25f,closing/speed2);
    const float x=dx+t*vx,z=dz+t*vz;
    return x*x+z*z<64.f;
}

// Estimate travel separately from chassis yaw. A sliding car can spin in a straight line.
struct CarMotion {
    float acceleration = 0, turn = 0, yaw_accel = 0, vertical = 0;
    static CarMotion estimate(const CarState& a, const CarState& b, float gap) {
        CarMotion m;
        // A 60 Hz stream sampled on 120 Hz physics ticks can deliver
        // consecutive ticks around a frame boundary or a brake edge.
        if (gap < .0075f || gap > .15f || a.key != b.key || a.car != b.car ||
            !(a.flags & b.flags & kCarDriven) || ((a.flags | b.flags) & kCarTeleport)) return m;
        float dv2 = 0, error2 = 0;
        for (int k = 0; k < 3; ++k) {
            const float dv = b.v[k] - a.v[k];
            const float d = (b.p[k] - a.p[k]) - .5f * gap * (a.v[k] + b.v[k]);
            dv2 += dv * dv;
            error2 += d * d;
        }
        // Never fit a crash impulse or a position reset as sustained tyre force.
        if (dv2 > 22.f * 22.f * gap * gap || error2 > .25f * .25f) return m;
        const int wheels = (a.flags & b.flags) >> 4;
        if (!wheels) {
            const float ay = (b.v[1] - a.v[1]) / gap;
            if (((a.flags | b.flags) >> 4) == 0 && ay < -5 && ay > -15)
                m.vertical = ay;
            return m;
        }
        if (!(wheels & (wheels - 1))) return m;   // only one tyre stayed planted
        const float u = std::sqrt(a.v[0]*a.v[0] + a.v[2]*a.v[2]);
        const float v = std::sqrt(b.v[0]*b.v[0] + b.v[2]*b.v[2]);
        const float dot = a.v[0]*b.v[0] + a.v[2]*b.v[2];
        if (dot <= 0 || v < .05f) return m;
        m.acceleration = std::clamp((v - u) / gap, -15.f, 12.f);
        if ((b.flags & kCarBrake) && m.acceleration > 0) m.acceleration = 0;
        if ((a.flags & kCarBrake) && !(b.flags & kCarBrake) && m.acceleration < 0) m.acceleration = 0;
        // The first sample crossing a brake edge includes some coasting.
        // Only increase observed deceleration when the wheel load already
        // produced a clear slowdown. Never infer braking from a lamp alone.
        if ((b.flags&kCarBrake) && !(a.flags&kCarBrake) && m.acceleration < -1.f)
            m.acceleration=std::min(m.acceleration,std::max(-10.f,m.acceleration*1.35f));
        if (std::min(u,v) < 1.f) return m;
        const float limit = std::min(1.8f, 16.f / v);
        const float path = std::atan2(b.v[0]*a.v[2] - b.v[2]*a.v[0], dot) / gap;
        m.turn = std::clamp(path, -limit, limit);
        // Follow a developing turn only when the tyres and body agree.
        // Countersteer, wheelspin and yaw alone cannot bend the travel path.
        const float yaw = .5f * (a.w[1] + b.w[1]);
        if (std::abs(path - yaw) < .15f && std::abs(b.steer) >= .02f && a.steer*b.steer >= 0) {
            m.yaw_accel = std::clamp((b.w[1] - a.w[1]) / gap, -3.f, 3.f);
            m.turn = std::clamp(path + .5f * gap * m.yaw_accel, -limit, limit);
        }
        // On rapid countersteer the latest path still points into the
        // previous bend. Unwind it towards zero, without guessing a turn
        // into the next lane until grounded motion confirms it.
        if (a.steer*b.steer < 0 && std::abs(b.steer-a.steer)>.035f &&
            std::abs(path-yaw)<.22f && m.turn*(b.w[1]-a.w[1])<0)
            m.yaw_accel=std::clamp((b.w[1]-a.w[1])/gap,-3.f,3.f);
        return m;
    }

    // Integrate over a short arc, then coast if more packets are missing.
    // Return the mean yaw rate for the quaternion, keeping the end rate in s.
    float advance(CarState& s, float dt) const {
        // Confirmed braking can persist through the full contact window.
        const bool braking = (s.flags & kCarBrake) && acceleration < 0;
        const float h = std::min(dt, braking ? .001f * kMaxExtrapolateMs : .18f);
        const float vx = s.v[0], vz = s.v[2];
        const float speed = std::sqrt(vx*vx + vz*vz);
        if (speed > .001f) {
            const float t = acceleration < 0 ? std::min(h, speed / -acceleration) : h;
            const float end = std::max(0.f, speed + acceleration * t);
            const float arc = turn*yaw_accel<0 ? std::min(t,-turn/yaw_accel):t;
            const float angle = arc * (turn + .5f * yaw_accel * arc);
            const float c = angle ? std::cos(.5f * angle) : 1.f;
            const float sn = angle ? std::sin(.5f * angle) : 0.f;
            const float x = c*vx + sn*vz, z = c*vz - sn*vx;
            const float distance = .5f * (speed + end) * t / speed;
            s.v[0] = (c*x + sn*z) * (end / speed);
            s.v[2] = (c*z - sn*x) * (end / speed);
            s.p[0] += x * distance + s.v[0] * (dt - t);
            s.p[2] += z * distance + s.v[2] * (dt - t);
        }
        s.p[1] += s.v[1] * dt + vertical * h * (dt - .5f * h);
        s.v[1] += vertical * h;
        s.w[1] += yaw_accel * h;
        return s.w[1] - .5f * yaw_accel * h*h / std::max(dt, 1.e-6f);
    }
};

// The states received for one car, in time order (the players' SnapBuffer, for a car).
// Times are session milliseconds WITH their fraction: at 100 km/h a whole millisecond is 3 cm,
// and a car stamped and sampled in whole milliseconds moved unevenly by that much every frame.
struct CarBuffer {
    CarMotion motion;
    float jitter_ms=0, previous_delay=-1;
    float centre_y=0, centre_z=0;
    double last_impact_ms=-1.e6;
    float drift[3]{};
    // A collision can separate two compressed shells by shifting their
    // positions without adding velocity. Learn the persistent part across
    // several short samples. Do not feed this back into momentum or yaw.
    void update_drift(double t,const CarState& s) {
        float residual[3]{}, largest[3]{};
        float span=0;
        if ((s.flags&kCarDriven) && !(s.flags&kCarTeleport) && t-last_impact_ms<1800.) {
            const CarState* b=&s;
            double end=t;
            for (auto i=snaps.rbegin();i!=snaps.rend() && span<.115f;++i) {
                const auto& a=i->s;
                const float dt=float(end-i->t)*.001f;
                if (dt<.006f || dt>.10f || !(a.flags&kCarDriven) || (a.flags&kCarTeleport) || a.key!=s.key) break;
                float from[3], to[3], error[3], e2=0, dv2=0;
                centre_offset(a,from); centre_offset(*b,to);
                for (int k=0;k<3;++k) {
                    const float dv=b->v[k]-a.v[k];
                    dv2+=dv*dv;
                    error[k]=b->p[k]-a.p[k]+(to[k]-from[k])-.5f*dt*(a.v[k]+b->v[k]);
                    e2+=error[k]*error[k];
                }
                // The solver can shift the shells in discrete pulses.
                // A 4 cm pulse in one 120 Hz tick is not a 4.8 m/s slide.
                if (dv2>2.25f || e2>std::max(.06f*.06f,4.f*dt*dt)) break;
                for (int k=0;k<3;++k) {
                    residual[k]+=error[k];
                    largest[k]=std::max(largest[k],std::abs(error[k]));
                }
                span+=dt;
                end=i->t;
                b=&a;
            }
        }
        for (int k=0;k<3;++k) {
            // Require supporting displacement beyond the largest pulse.
            // A one-off correction is already present in the new pose.
            const float support=std::abs(residual[k])-largest[k];
            const bool repeated=span>=.045f && support>.25f*largest[k];
            const float rate=repeated ? std::clamp(residual[k]/span,-.8f,.8f):0.f;
            drift[k]=span>=.045f ? .5f*(drift[k]+rate):0;
        }
    }
    void set_centre(float y,float z) {
        if (y!=centre_y || z!=centre_z) { smooth.forget(); for (float& d:drift) d=0; }
        centre_y=y; centre_z=z;
    }
    // The packet contains the body origin, but velocity is measured at
    // the centre of mass. Rotate its local offset into the world frame.
    void centre_offset(const CarState& s,float (&out)[3]) const {
        const auto& q=s.q;
        const float x=q[0], y=q[1], z=q[2], w=q[3];
        out[0]=2*((x*y-z*w)*centre_y+(x*z+y*w)*centre_z);
        out[1]=(1-2*(x*x+z*z))*centre_y+2*(y*z-x*w)*centre_z;
        out[2]=2*(y*z+x*w)*centre_y+(1-2*(x*x+y*y))*centre_z;
    }
    float confidence(double age) const {
        const float irregular=std::clamp((jitter_ms-4.f)/30.f,0.f,1.f);
        return 1.f-irregular*std::clamp(float(age-60.+jitter_ms)/200.f,0.f,.85f);
    }
    // Interest management can send distant drivers very sparsely. Keep
    // drawing them, but don't collide with a long guess or a frozen car.
    bool contact_current(double shown_ms, double seconds_since_rx) const {
        if (snaps.empty()) return false;
        const auto& last = snaps.back();
        const auto& s = last.s;
        const float speed2 = s.v[0]*s.v[0] + s.v[1]*s.v[1] + s.v[2]*s.v[2];
        const float spin2 = s.w[0]*s.w[0] + s.w[1]*s.w[1] + s.w[2]*s.w[2];
        if (speed2 < .25f && spin2 < .04f) return true;
        return stall_ms==0 && std::max(shown_ms - last.t, seconds_since_rx * 1000.) <= kMaxExtrapolateMs;
    }
    struct Snap { double t; CarState s; };
    std::deque<Snap> snaps;
    uint32_t dropped = 0;
    float    lag_ms = 0.0f;

    double delay_ms() const { return std::clamp(double(lag_ms) + 50.0, double(kInterpDelayMs), double(kMaxInterpDelayMs)); }
    // The delay in use: it follows delay_ms() at 1 % of the time that passes, so a late packet
    // makes the car run 1 % slow for a moment instead of jumping back (and forward again later).
    double delay_now = double(kInterpDelayMs);
    double advance_delay(double passed_ms) {
        const double step = 0.01 * std::clamp(passed_ms, 0.0, 200.0);
        delay_now += std::clamp(delay_ms() - delay_now, -step, step);
        return delay_now;
    }

    bool add(double t, const CarState& s, double now) {
        if (!car_is_sane(s)) { ++dropped; return false; }
        {
            const float lag = float(std::clamp(now - t, 0.0, 2000.0));
            lag_ms = lag > lag_ms ? lag : lag_ms + (lag - lag_ms) * 0.01f;
        }
        if (!snaps.empty()) {
            const double last = snaps.back().t;
            if (t <= last) {
                if (last - t < 5000.0) { ++dropped; return false; }
                snaps.clear();
            }
        }
        // (2026-12-13, the review: a DRIVEN car far from this client is told ten, two or one-in-two-seconds times a second
        //  - car_interest.h - and was carried on for a quarter of a second: beyond 1.2 km it went and stood by turns. It is
        //  carried on as long as its states are apart, and a quarter more.)
        const float arrival=float(std::clamp(now-t,0.,2000.));
        if (snaps.empty() || (s.flags&kCarTeleport)) jitter_ms=0;
        else jitter_ms+=.125f*(std::abs(arrival-previous_delay)-jitter_ms);
        previous_delay=arrival;
        stall_ms=0;
        motion = snaps.empty() ? CarMotion{} : CarMotion::estimate(snaps.back().s, s, float(t - snaps.back().t) * .001f);
        if (snaps.empty() || (s.flags & kCarTeleport) || ((s.flags^snaps.back().s.flags)&kCarDriven)) {
            smooth.forget();
            last_impact_ms=-1.e6;
        } else if (s.flags&kCarDriven) {
            const auto& a=snaps.back();
            const float dt=float(t-a.t)*.001f;
            float dv2=0;
            for (int k=0;k<3;++k) {
                const float dv=s.v[k]-a.s.v[k];
                dv2+=dv*dv;
            }
            const float threshold=std::max(1.6f,dt*32.f);
            if (dt<.16f && dv2>threshold*threshold) last_impact_ms=t;
        }
        carry_ms = float(kMaxExtrapolateMs);
        if (!snaps.empty() && (s.flags & kCarDriven) && t - snaps.back().t < 4000.0) carry_ms = float(std::clamp(1.25 * (t - snaps.back().t) + 60.0, double(kMaxExtrapolateMs), 2600.0));
        update_drift(t,s);
        snaps.push_back({ t, s });
        while (snaps.size() > 64) snaps.pop_front();
        clock.arrived(now - t);
        return true;
    }
    float carry_ms = float(kMaxExtrapolateMs);      // how long past its newest state it is carried on

    struct Sample { CarState s; bool teleported = false; bool extrapolated = false; bool valid = false; };

    // ---- SHOWN WHERE IT IS NOW (2026-12-05; the owner: "lan delay. other player car is far from where it is
    // really"; docs/ARCHITECTURE.md "Remote cars: where they really are") ----
    // A car was shown kCarDelay (100 ms) and more in the past, between two states: at 30 m/s 3 m behind, and
    // the delay grew with every late packet (lag + 50 ms, falling back at 1 %) - measured 4 - 9 m on a LAN.
    // Now it is shown at the session's NOW: from its newest state on along its velocity and turn for the
    // time that state took to come (a LAN: a frame or two), and what a new state corrects of that fades
    // over kCarSmoothS instead of jumping. When the sender's stamps come in AHEAD of our clock (its clock
    // runs ahead of ours: floor_ms < 0) the car is shown that much later, as the sender has it now.
    PresentClock     clock;      // (the moment shown and the correction's fading: shared with the players on foot, SnapBuffer::present)
    SmoothCorrection smooth;
    static constexpr float kCarSmoothS = 0.10f;   // a correction fades with this time constant
    static constexpr float kCarSnapM = 3.0f;      // ... unless it is larger: then it is taken at once
    double stall_ms=0;
    void forget_sender() {
        const float y = centre_y, z = centre_z;
        *this = CarBuffer{};
        centre_y = y; centre_z = z;
    }
    // `now`: the session's time (ms) of this frame; `passed_ms`: since the last call. The time it is shown
    // at is now + clock.lead_now (rt_out).
    Sample present(double now, double passed_ms, double* rt_out = nullptr) {
        const double passed = std::clamp(passed_ms, 0.0, 200.0);
        double rt = clock.at(now, passed);
        // A frame hitch can pause both peers. With no pose newer than
        // the start of the hitch, allow only the six physical catch-up
        // ticks in game_loop.cpp. Wait for fresh evidence before contact.
        if (!snaps.empty() && (snaps.back().s.flags & kCarDriven)) {
            if (passed_ms>100) {
                smooth.forget();
                if (rt-snaps.back().t>=passed_ms-5) stall_ms+=passed_ms-50.;
            }
            if (stall_ms>0) rt=std::max(snaps.back().t,rt-stall_ms);
        }
        if (rt_out) *rt_out = rt;
        Sample o = sample(rt);
        if (!o.valid) { smooth.forget(); return o; }
        // Advance the previous pose with midpoint velocity under tyre forces.
        // Exclude discontinuities so an impact can't pull the car through its target.
        if (smooth.shown_ok && (o.s.flags & kCarDriven) && passed > 0 && passed < 80) {
            const float bound = .022f * float(passed);
            for (int k = 0; k < 3; ++k) {
                const float dv = o.s.v[k] - smooth.shown_v[k];
                if (std::abs(dv) < bound) smooth.shown_v[k] += .5f * dv;
            }
        }
        float pivot[3]{};
        if ((o.s.flags&kCarDriven) && (centre_y!=0 || centre_z!=0)) {
            // Extrapolation advanced the mass centre linearly. Smooth that
            // trajectory, then recover the origin using the updated attitude.
            float from[3];
            centre_offset(o.extrapolated ? snaps.back().s:o.s,from);
            centre_offset(o.s,pivot);
            for (int k=0;k<3;++k) o.s.p[k]+=from[k];
        }
        const float impact=std::clamp(float((last_impact_ms+1800.-rt)/600.),0.f,1.f);
        float visual_v[3];
        const float carry=o.extrapolated ? float(std::min(rt-snaps.back().t,100.))*.001f:0;
        for (int k=0;k<3;++k) {
            o.s.p[k]+=drift[k]*carry;
            visual_v[k]=o.s.v[k]+(carry>0 ? drift[k]:0);
        }
        smooth.apply(o.s.p, visual_v, float(passed) * 0.001f, o.teleported, kCarSmoothS-.065f*impact, kCarSnapM);
        // Bound how far visual easing can move a driver's contact surface
        // after a correction. Apply the same position to rendering and physics.
        if ((o.s.flags & kCarDriven) && rt - snaps.back().t <= kMaxExtrapolateMs) {
            const float x = smooth.corr[0], z = smooth.corr[2];
            const float d2=x*x+z*z+impact*smooth.corr[1]*smooth.corr[1];
            const float limit=.06f-.035f*impact;
            if (d2 > limit*limit) {
                const float scale = limit / std::sqrt(d2);
                for (int k=0;k<3;++k) {
                    if (k==1 && impact<=0) continue;
                    o.s.p[k] += smooth.corr[k] * (scale - 1.f);
                    smooth.corr[k] *= scale;
                    smooth.shown_p[k] = o.s.p[k];
                }
            }
        }
        // After a hard blow the usual correction keeps carrying the car
        // through its neighbour. Bound that error along the impulse alone.
        // Leave cornering, normal braking and tangential smoothing intact.
        if (o.extrapolated && snaps.size()>=2 && rt-snaps.back().t<120.0) {
            const auto& a=snaps[snaps.size()-2];
            const auto& b=snaps.back();
            const float gap=float(b.t-a.t)*.001f;
            if (gap>0 && gap<=.12f && !(b.s.flags & kCarTeleport)) {
                float dv[3], dv2=0, along=0;
                for (int k=0;k<3;++k) {
                    dv[k]=b.s.v[k]-a.s.v[k];
                    dv2+=dv[k]*dv[k];
                    along+=dv[k]*smooth.corr[k];
                }
                // Require both an appreciable velocity step and more than
                // four g. A long packet gap alone is no sign of an impact.
                const float threshold=std::max(2.f,40.f*gap);
                if (dv2>threshold*threshold && along<0) {
                    const float cut=std::max(0.f,-along-.04f*std::sqrt(dv2))/dv2;
                    for (int k=0;k<3;++k) {
                        smooth.corr[k]+=dv[k]*cut;
                        o.s.p[k]+=dv[k]*cut;
                        smooth.shown_p[k]=o.s.p[k];
                    }
                }
            }
        }
        for (int k=0;k<3;++k) o.s.p[k]-=pivot[k];
        return o;
    }

    Sample sample(double rt) const {
        Sample o;
        if (snaps.empty()) return o;
        o.valid = true;
        if (rt <= snaps.front().t) { o.s = snaps.front().s; return o; }
        if (rt >= snaps.back().t) {
            // Sparse long-distance streams can coast beyond the contact window.
            const float dt = float(std::min(rt - snaps.back().t, double(carry_ms))) * 0.001f;
            o.s = snaps.back().s;
            float w[3] = {o.s.w[0], o.s.w[1], o.s.w[2]};
            if (o.s.flags & kCarDriven) {
                auto predicted=motion;
                // Unstable spacing makes a second derivative especially noisy.
                // Keep measured steering and braking even if the next packet is late.
                predicted.yaw_accel*=confidence(rt-snaps.back().t);
                w[1] = predicted.advance(o.s, dt);
            } else {
                const float* v = o.s.v;
                const float wxv[3] = { w[1] * v[2] - w[2] * v[1], w[2] * v[0] - w[0] * v[2], w[0] * v[1] - w[1] * v[0] };
                for (int i = 0; i < 3; ++i) o.s.p[i] += v[i] * dt + 0.5f * wxv[i] * dt * dt;
            }
            const float wl = std::sqrt(w[0] * w[0] + w[1] * w[1] + w[2] * w[2]);
            if (wl * dt > 1e-6f) {
                const float h = 0.5f * wl * dt, sh = std::sin(h) / wl;
                const float r[4] = { w[0] * sh, w[1] * sh, w[2] * sh, std::cos(h) };      // (x y z w) the turn in dt, world frame: r * q
                const float* q = snaps.back().s.q;
                o.s.q[0] = r[3] * q[0] + r[0] * q[3] + r[1] * q[2] - r[2] * q[1];
                o.s.q[1] = r[3] * q[1] - r[0] * q[2] + r[1] * q[3] + r[2] * q[0];
                o.s.q[2] = r[3] * q[2] + r[0] * q[1] - r[1] * q[0] + r[2] * q[3];
                o.s.q[3] = r[3] * q[3] - r[0] * q[0] - r[1] * q[1] - r[2] * q[2];
            }
            o.extrapolated = rt > snaps.back().t;
            if (rt - snaps.back().t > double(carry_ms)) { for (int i = 0; i < 3; ++i) o.s.v[i] = o.s.w[i] = 0.0f; for (float& f : o.s.spin) f = 0.0f; }
            return o;
        }
        for (size_t i = snaps.size() - 1; i > 0; --i) {
            if (snaps[i - 1].t > rt) continue;
            const Snap& a = snaps[i - 1];
            const Snap& b = snaps[i];
            const float gap = float(b.t - a.t) * 0.001f;
            float d2 = 0.0f, sp2 = 0.0f;
            for (int k = 0; k < 3; ++k) { const float d = b.s.p[k] - a.s.p[k]; d2 += d * d; sp2 += std::max(a.s.v[k] * a.s.v[k], b.s.v[k] * b.s.v[k]); }
            const float allow = kTeleportDistance + 1.5f * std::sqrt(sp2) * gap;
            if ((b.s.flags & kCarTeleport) || d2 > allow * allow) { o.s = b.s; o.teleported = true; return o; }
            const float t = float((rt - a.t) / std::max(b.t - a.t, 1e-3));
            // (states far apart in time - a parked car's, a second apart - are joined by a straight
            //  line: the curve through two velocities is only right while they describe the way between)
            o.s = mix_car(a.s, b.s, t, gap < 0.25f ? gap : 0.0f);
            return o;
        }
        o.s = snaps.back().s;
        return o;
    }
};

}  // namespace vibe::net
