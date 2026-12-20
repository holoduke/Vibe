#pragma once
#include "engine/place_marks.h"
#include "npc/npc.h"
namespace vibe {
std::vector<place_marks::Mark> place_marks_read(const char* uri,glm::vec3 base);
void npc_commute_set(npc::World& world,float water_level);
void npc_beach_cars_set(npc::World& world);
}
