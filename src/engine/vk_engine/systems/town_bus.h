#pragma once
// vehicles/town_bus.cpp: a system of the engine (engine/systems.h). New functions and variables of it go here.
#include "engine/vk_engine.h"

namespace vibe {

using TownBusSys = VulkanEngine::Sys<struct TownBusSysTag>;

template<> struct VulkanEngine::Sys<TownBusSysTag> : SysBase {
    using SysBase::SysBase;

    void      bus_lights(std::vector<glm::vec4>& out) const;
    void      bus_place(const std::vector<npc::View>& views, float dt);
    glm::mat4 bus_body_frame(glm::vec3 pos, float yaw, bool on_wheels) const;      // its frame as drawn (on its four wheels' ground)
    void      bus_parts(std::vector<const CastleMeshGpu*>& out) const;
};

} // namespace vibe
