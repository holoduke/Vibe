#pragma once
// places/power_station.cpp, places/station_detail.cpp, places/quarry.cpp: a system of the engine (engine/systems.h). New functions and variables of it go here.
#include "engine/vk_engine.h"

namespace vibe {

using PowerStationSys = VulkanEngine::Sys<struct PowerStationSysTag>;

template<> struct VulkanEngine::Sys<PowerStationSysTag> : SysBase {
    using SysBase::SysBase;

    void      stdet_init();
    void      stdet_poll();
    void      stdet_destroy();
    bool      stdet_juke_in_reach() const;
    bool      stdet_use();      // E at the jukebox: the next record
    void      stdet_hud();
    void      quarry_init();
    void      quarry_destroy();
    void      quarry_tick(float dt, float fast);      // (npc_tick) the lorries: made, stepped, sent; the crusher's sound; dust
    void      quarry_views(std::vector<npc::View>& views);      // (npc_tick) the lorries after the NPC world's and the ambulances' views
    void      quarry_place_loads();      // (npc_tick) the heap in each body
    void      quarry_obstacles(std::vector<npc::Obstacle>& obs) const;      // (jeep.cpp) the traffic keeps clear of them
    void      power_init();
    void      power_poll();
    void      power_parts(std::vector<const CastleMeshGpu*>& out) const;
    void      power_destroy();
    void      power_lamps_near(glm::vec3 eye, float reach, std::vector<glm::vec3>& out) const;
    void      power_fx(glm::vec3 eye, float night, float now, float px_ang, const std::function<void(glm::vec3, float, float, float, glm::vec3)>& glow,
                       const std::function<void(const std::vector<glm::vec3>&, const std::vector<float>&, const std::vector<float>&, glm::vec3)>& wire,
                       const std::function<void(glm::vec3, float, float, float, float, float, float, float)>& steam);
};

} // namespace vibe
