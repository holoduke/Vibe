#pragma once
// The city's own code behind the engine's RocketSys (engine/vk_engine/systems/rocket.h: what each function is asked): rocket.cpp.
#include "engine/vk_engine/systems/rocket.h"

namespace vibe {
using RocketCity = VulkanEngine::Sys<struct RocketCityTag>;

template<> struct VulkanEngine::Sys<RocketCityTag> final : RocketSys {      // (a member of the engine: it may use its private parts)
    using RocketSys::RocketSys;


    void place_office();      // (rocket.cpp) the pavilion by the launch pad
    void place_gasstation();      // (rocket.cpp) the service station on the coast highway (tools/gasstation)
    void rocket_toggle_camera() override;
    void place_launch_site() override;
    void init_rocket_meshes() override;
    void destroy_rocket() override;
    void tick_rocket(float dt) override;
    bool rocket_button_in_reach() const;
    bool rocket_press_button() override;
    bool rocket_view(glm::dvec3 pos, glm::vec3 axis, glm::vec3 eye, glm::mat4& model, float& scale, glm::vec3* rel_out = nullptr) const override;
    void draw_rocket(VkCommandBuffer cmd, const glm::mat4& vp, const glm::mat4& prev_vp, bool depth_only, VkPipelineLayout shadow_layout) override;
    void rocket_build_fx(glm::vec3 eye, float px_ang, std::vector<RocketFxStrip>& strips, std::vector<RocketFxFlash>& flashes) const override;
    void draw_rocket_hud() override;
    void rocket_net_event(const net::Event& e) override;
    void rocket_net_send();      // (rocket.cpp) ours, to the others: on the button, then every 2 s while it counts or flies
};
} // namespace vibe
