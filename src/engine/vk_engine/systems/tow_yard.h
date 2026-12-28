#pragma once
// What the engine asks of a level's own code here, and what it gets without one: the city's is levels/city/code/tow_yard_city.h
// (how it gets here: engine/level_code.h). What only that code needs goes there, not in this file.
#include "engine/vk_engine.h"

namespace vibe {

using TowYardSys = VulkanEngine::Sys<struct TowYardSysTag>;

template<> struct VulkanEngine::Sys<TowYardSysTag> : SysBase {
    using SysBase::SysBase;

    // THE TOW YARD (levels/city/code/tow_yard.cpp, 2026-12-09): the players' cars left in a lane are reported to the recovery
    // trucks (tow_yard_scan, the authority, every second); a towed car is parked in the yard (tow_yard_winched: a
    // players' car at once, an NPC car's record kept; tow_yard_delivered: the NPC car made a players' car in a free bay)
    virtual void tow_yard_scan(float, npc::Works&, std::vector<uint32_t>&) {}
    virtual bool tow_yard_winched(uint32_t, int) { return false; }      // true: the wreck was a players' car
    virtual void tow_yard_delivered(uint32_t) {}
    virtual void tow_yard_feed(npc::Works&) {}      // (2026-12-10: the trucks bring NPC wrecks to the yard itself - the gate, the free bays)
    virtual void tow_yard_note(uint32_t, int) {}
    virtual void tow_yard_forget(uint32_t, bool) {}
    virtual void tow_yard_set(uint32_t, glm::vec3, float) {}
    virtual void tow_yard_drop(uint32_t) {}
    virtual void tow_yard_hurry(size_t) {}      // (custody_world.cpp) that players' car is due for the recovery truck now
    virtual bool tow_yard_truck_spot(glm::vec3&, float&) { return false; }      // (car_models.cpp) where the yard's own truck is parked; false: no yard
    virtual bool tow_yard_view(glm::vec3&, glm::vec3&) { return false; }      // (works_world.cpp, VIBE_WORKS_CAM) where to stand to watch its gate and bays
};

} // namespace vibe
