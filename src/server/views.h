// WHAT EACH CLASS OF ENTITY PUTS ON THE WIRE (replication.h Ent), and how a client turns what it was told
// back into what the game draws: the NPC world's views, the lights, the booms, the flares, the sharks.
// The packing and the unpacking of a class stand side by side here so that they cannot drift apart
// (tests/test_server.cpp, [net]).
#pragma once

#include "npc/npc.h"
#include "server/replication.h"
#include "server/world.h"

#include <vector>

namespace vibe::server {

// ---- somebody or a car of the NPC world -----------------------------------------------------------
// Not in the world at all (a car that is not out, somebody who is not there and in no car): no entity.
inline bool view_absent(const npc::View& v) { return v.hidden && (v.kind == npc::Kind::Car || v.car == npc::kNoCar); }
// The slow part, 16 bytes: kind | pose | seat | hidden; look; the car (2); act | style; item; mood; aim (3 x 3, cm).
// A pedestrian's mood bit 7 selects a recovery cue in place of aim. Its
// 50 ms tick uses byte 14 for the high bits during long limps.
// Bit 6 selects a social cue in place of aim for free walkers and idle onlookers.
// Tick units are 50 ms for actions and social cues, 200 ms for a performance. Somebody who sits in a car has no place of
// his own on the wire (the car's is his).
void pack_view(const npc::View& v, Ent& e);
// False: not a view a sound server sends.
bool unpack_view(const Shown& s, npc::View& v);
// Every view of the list as an entity. `cut` (per view number, kept by the caller between calls) and
// `stamp_ms`: a change that is no movement - an act begun or ended, sat down or got up, into or out of a
// car - is noted with the time of this state, so that no client blends across it.
// (2026-12-13, protocol 57: and how it MOVES - how fast a car's heading turns and how steep its way is, measured
// from one step of the world to the next: the client carries it on by them - replication.h predict)
// (2026-12-13, protocol 60: and whether it BRAKES OR PULLS AWAY - view_accel: the last kPaceN paces of a car all rising or
// all falling are an acceleration, their slope; a pace that swells and ebbs round its mean - a car at a coarser level of
// simulation - is none)
constexpr int kPaceN = 5;
constexpr float kAccelMin = 0.5f, kAccelMax = 12.0f;      // m/s2: under the first it is an even pace
float view_accel(const float* pace, const float* dt, int n);
struct ViewCut { uint8_t act = 0, sit = 0, hidden = 0, kind = 0; bool have = false; uint32_t at = 0;
                 glm::vec3 pos{0.0f}; float yaw = 0.0f, turn = 0.0f, grade = 0.0f, pace = 0.0f; uint32_t stamp = 0; bool moved = false, paced = false;
                 bool leap = false; glm::vec3 leap_pos{0.0f}; uint32_t leap_stamp = 0;         // (a car carried along its route in leaps: views.cpp)
                 glm::vec3 even{0.0f}; float even_pace = 0.0f, gear = 1.0f; uint32_t leap_last = 0, gear_stamp = 0;         // (... the even car the clients are told instead, and its last leap)
                 float accel = 0.0f, ph[kPaceN] = {}, pdt[kPaceN] = {}; uint8_t pn = 0; };      // (its acceleration, from its last paces: view_accel)
void views_to_ents(const std::vector<npc::View>& views, uint32_t stamp_ms, std::vector<ViewCut>& cut, std::vector<Ent>& out);
// A client's views from what it was told (those not told: not in the world, as npc::World::apply leaves them).
// Always npc::kMaxViews of them.
void views_from_shown(const std::vector<Shown>& shown, std::vector<npc::View>& out);

// ---- the lights, the booms, the flares, the sharks ------------------------------------------------
void world_to_ents(const World& w, std::vector<Ent>& out);
// The client's side: `rep` as it is shown at the server's time `now_ms` (Replica::advance has been called),
// `dt` the frame's seconds (the booms move and the sharks' tails beat between what is told).
void show(World& w, const Replica& rep, double now_ms, float dt);

}  // namespace vibe::server
