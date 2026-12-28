#pragma once
// What the engine asks of a level's own code here, and what it gets without one: the city's is levels/city/code/rocket_city.h
// (how it gets here: engine/level_code.h). What only that code needs goes there, not in this file.
#include "engine/vk_engine.h"

namespace vibe {

using RocketSys = VulkanEngine::Sys<struct RocketSysTag>;

template<> struct VulkanEngine::Sys<RocketSysTag> : SysBase {
    using SysBase::SysBase;
    virtual void rocket_toggle_camera() {}
    virtual void place_launch_site() {}
    virtual void init_rocket_meshes() {}
    virtual void destroy_rocket() {}
    virtual void tick_rocket(float) {}
    virtual bool rocket_press_button() { return false; }
    virtual bool rocket_view(glm::dvec3, glm::vec3, glm::vec3, glm::mat4&, float&, glm::vec3* /*rel_out*/ = nullptr) const { return false; }
    virtual void draw_rocket(VkCommandBuffer, const glm::mat4&, const glm::mat4&, bool, VkPipelineLayout) {}
    virtual void rocket_build_fx(glm::vec3, float, std::vector<RocketFxStrip>&, std::vector<RocketFxFlash>&) const {}
    virtual void draw_rocket_hud() {}
    virtual void rocket_net_event(const net::Event&) {}      // (rocket.cpp) another player's launch: the count, the flight's time
};

} // namespace vibe
