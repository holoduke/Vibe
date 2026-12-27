#pragma once
// places/doors.cpp, places/gates.cpp: a system of the engine (engine/systems.h). New functions and variables of it go here.
#include "engine/vk_engine.h"

namespace vibe {

using DoorsSys = VulkanEngine::Sys<struct DoorsSysTag>;

template<> struct VulkanEngine::Sys<DoorsSysTag> : SysBase {
    using SysBase::SysBase;

    // The gates' barriers (vk_engine/gates.cpp; the rules: npc/gate.h): booms that rise for a car and fall behind it.
    void      gates_setup();
    void      wdoor_tick(float dt);
    void      wdoor_parts(std::vector<const CastleMeshGpu*>& out) const;
    void      wdoor_player_colliders(std::vector<collision::AABB>& out) const;
    bool      wdoor_use();
    void      wdoor_package_arrived(const std::string& id);      // (doors.cpp) a package that came while the game runs: its designs' doors are hung at the next tick
    void      wdoor_hud();
    uint64_t  wdoor_signature() const;
    void      gates_space(npc::VehicleSpace& V, float dt);
    void      gates_obstacles(std::vector<npc::Obstacle>& obs) const;
    void      gates_parts(std::vector<const CastleMeshGpu*>& out) const;
};

} // namespace vibe
