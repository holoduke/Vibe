#pragma once
// What the engine asks of a level's own code here, and what it gets without one: the city's is levels/city/code/power_station_city.h
// (how it gets here: engine/level_code.h). What only that code needs goes there, not in this file.
#include "engine/vk_engine.h"

namespace vibe {

using PowerStationSys = VulkanEngine::Sys<struct PowerStationSysTag>;

template<> struct VulkanEngine::Sys<PowerStationSysTag> : SysBase {
    using SysBase::SysBase;

    virtual void stdet_init() {}
    virtual void stdet_poll() {}
    virtual void stdet_destroy() {}
    virtual bool stdet_use() { return false; }      // E at the jukebox: the next record
    virtual void stdet_hud() {}
    virtual void juke_told(uint32_t, int) {}      // (multiplayer.cpp) the diner's jukebox: which record began when, by the session's clock
    virtual void juke_now(uint32_t&, int&) {}
    virtual void quarry_init() {}
    virtual void quarry_destroy() {}
    virtual void quarry_tick(float, float) {}      // (npc_tick) the lorries: made, stepped, sent; the crusher's sound; dust
    virtual void quarry_views(std::vector<npc::View>&) {}      // (npc_tick) the lorries after the NPC world's and the ambulances' views
    virtual void quarry_place_loads() {}      // (npc_tick) the heap in each body
    virtual void quarry_obstacles(std::vector<npc::Obstacle>&) const {}      // (jeep.cpp) the traffic keeps clear of them
    virtual void power_init() {}
    virtual void power_poll() {}
    virtual void power_parts(std::vector<const CastleMeshGpu*>&) const {}
    virtual void power_destroy() {}
    virtual void power_lamps_near(glm::vec3, float, std::vector<glm::vec3>&) const {}
    virtual void power_fx(glm::vec3, float, float, float, const std::function<void(glm::vec3, float, float, float, glm::vec3)>&, const std::function<void(const std::vector<glm::vec3>&, const std::vector<float>&, const std::vector<float>&, glm::vec3)>&, const std::function<void(glm::vec3, float, float, float, float, float, float, float)>&) {}
};

} // namespace vibe
