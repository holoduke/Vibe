#pragma once
// people/seat_back.cpp: a system of the engine (engine/systems.h). New functions and variables of it go here.
#include "engine/vk_engine.h"
#include "anim/seat_rest.h"

#include <vector>

namespace vibe {

namespace npc { struct View; }

using SeatBackSys = VulkanEngine::Sys<struct SeatBackSysTag>;

template<> struct VulkanEngine::Sys<SeatBackSysTag> : SysBase {
    using SysBase::SysBase;

    // What is behind somebody who sits (anim/seat_rest.h): the back of the seat, a wall close by, or nothing. Looked for once, by three
    // rays through the solid things of the world, when he has sat down; `rides`: in a bus or the like, whose seats have a back.
    anim::seatrest::Back seat_back(const npc::View& v, bool rides, float dt);

    struct Found { glm::vec3 at{ 1e9f }; anim::seatrest::Back want, now; uint32_t frame = 0; bool rides = false; float again = 0.0f; };      // (again: seconds until he is looked at once more, while there is nothing behind him)
    std::vector<Found> found_;      // by the person's number
};

} // namespace vibe
