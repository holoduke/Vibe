#pragma once
// places/tow_yard.cpp: a system of the engine (engine/systems.h). New functions and variables of it go here.
#include "engine/vk_engine.h"

namespace vibe {

using TowYardSys = VulkanEngine::Sys<struct TowYardSysTag>;

template<> struct VulkanEngine::Sys<TowYardSysTag> : SysBase {
    using SysBase::SysBase;

    // THE TOW YARD (places/tow_yard.cpp, 2026-12-09): the players' cars left in a lane are reported to the recovery
    // trucks (tow_yard_scan, the authority, every second); a towed car is parked in the yard (tow_yard_winched: a
    // players' car at once, an NPC car's record kept; tow_yard_delivered: the NPC car made a players' car in a free bay)
    void      tow_yard_scan(float dt, npc::Works& works, std::vector<uint32_t>& reported);
    bool      tow_yard_winched(uint32_t wreck, int view);      // true: the wreck was a players' car
    void      tow_yard_delivered(uint32_t wreck);
    void      tow_yard_feed(npc::Works& works);      // (2026-12-10: the trucks bring NPC wrecks to the yard itself - the gate, the free bays)
    void      tow_yard_note(uint32_t wreck, int view);
    void      tow_yard_forget(uint32_t wreck, bool unseen);
    void      tow_yard_set(uint32_t wreck, glm::vec3 pos, float yaw);
    void      tow_yard_drop(uint32_t wreck);
    bool      yard_make(net::NpcCarTaken t, glm::vec4 at, const char* what);
};

} // namespace vibe
