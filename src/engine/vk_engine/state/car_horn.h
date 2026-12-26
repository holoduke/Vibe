#pragma once
// The horns that sound and the drivers near (vehicles/car_horn.cpp; the rules: npc/horn.h).
#include "npc/horn.h"

#include <glm/glm.hpp>

#include <cstdint>
#include <unordered_map>
#include <vector>

namespace vibe {

struct CarHorns {
    struct Driver { npc::horn::Driver d; glm::vec3 at{0.0f}; bool near_ = false; };
    std::vector<Driver> drivers;                         // by the view's number
    struct Voice { uint32_t src = 0; int kind = 0; bool on = false, live = false; float quiet = 0.0f, since = 1e9f; };
    std::unordered_map<int, Voice> voices;               // by the view's number; 100000 + its number in jeep_all_: a players' car
    struct Heard { glm::vec3 pos; float t; float share; uint32_t seq; };
    std::vector<Heard> heard;                            // sounded just now: who looks round (npc_world.cpp, the look layer)
    uint32_t seq = 0;
    int clip[3] = { 0, 0, 0 };                           // carhorn::Kind: 0 not asked for yet, 1 there, -1 none
};

}  // namespace vibe
