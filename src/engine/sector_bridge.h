#pragma once
// A ROAD'S BRIDGE (2026-12-29, the owner: "there is no bridge over the river"). A stretch of a road's line (sector_roads.h Bridge, `bridge <from> <to>
// <water>` in a `ways` file) goes over a river: the ground under it stays the river's.
//
//   WHAT IS SEEN: a bridge of hewn granite like the tunnels' portals: round arches of some 16 m on piers with a pointed nose on either side against
//   the current, a ring of dressed stones round each, a band of stone at the road's height, a walkway and a wall on both sides, a pillar at each end.
//   Made of the line like the rest of the road (mesh_text); from afar its outline alone.
//   WHAT IS STOOD ON: the road's field has the deck and its walkways (Field::floor), but not for who is under it (bridge_who).
#include "engine/sector_roads_text.h"

#include <atomic>

namespace vibe::sector_roads {

constexpr float kBridgeWalk = 0.85f, kBridgeOut = 1.27f;      // m outside the road's edge: its walkway's far side; its own face
constexpr float kBridgeWall = 1.18f;                          // m: its walls' top over the road's edge

bool bridged(const Line& l, float u);                        // (u: metres from its first point)
// The line without its tunnels and its bridges: where ground is made for it. `more`: so many metres into each.
std::vector<Line> ground_parts(const Line& l, float more = 0.0f);
void draw_bridges(Text& T, const Where& at);
void bridge_triangles(const Line& l, const std::function<glm::vec3(glm::vec3)>& to, std::vector<glm::vec3>& out);
// How high the player is, once a frame: a deck is no floor for somebody in the river under it.
std::atomic<float>& bridge_who();

}  // namespace vibe::sector_roads
