#pragma once
// The shuttle bus's line (bus_line.cpp).
#include "npc/npc.h"

#include <glm/glm.hpp>

#include <functional>
#include <vector>

namespace vibe {

// The launch pad's car park: where the bus stops by the coast road there (a stop either side of the road, 12 m before and after).
inline constexpr glm::vec2 kLaunchBusStop{ 1680.0f, 760.0f };
// Every place whose stops stand by the course: that one and the one by the mine's haul road, worked out from the roads
// (vk_engine/places/highway_furniture.cpp leaves the guard rail, lamps and reflector posts out there). The airbase has a bus
// station of its own since 2026-12-27 (engine/bus_station.h).
std::vector<glm::vec2> bus_stop_hints(glm::vec3* mine_work = nullptr);
// Gives the NPC world its bus line; before populate. `ground`: what a wheel stands on.
void npc_bus_set(npc::World& w, const std::function<float(float, float)>& ground);

}  // namespace vibe
