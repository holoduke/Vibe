#pragma once
// places/rocket.cpp, vehicles/spacejets.cpp: a system of the engine (engine/systems.h). New functions and variables of it go here.
#include "engine/vk_engine.h"

namespace vibe {

using RocketSys = VulkanEngine::Sys<struct RocketSysTag>;

template<> struct VulkanEngine::Sys<RocketSysTag> : SysBase {
    using SysBase::SysBase;

    void prepare_jet_breakup();
    void spawn_jet_breakup(const SpacejetFlight& f);
    void tick_jet_debris(float dt);
    void init_spacejet();
    void destroy_spacejet();
    void tick_spacejet(float dt);      // move + spawn + despawn
    void tick_jet_audio(float dt);      // predictive flyby sounds
    void      place_house(game::Level& lv, glm::vec3 hp);      // (rocket.cpp)
    void      place_office();      // (rocket.cpp) the pavilion by the launch pad
    void      place_gasstation();      // (rocket.cpp) the service station on the coast highway (tools/gasstation)
    void      shelters_near(glm::vec3 eye, float reach, std::vector<Shelter>& out, size_t max_n) const;
    // The engine's coordinates have just shifted by whole tiles (old = new + s): what the
    // renderer remembers of the last frame in coordinates is shifted with them, so that
    // nothing reads the shift as motion (rocket.cpp globe_shift_history).
    void globe_shift_history(glm::dvec2 s);
    void globe_update();      // re-anchor when the player has left the chart's reach
    void globe_enter(const struct GlobeChartRef& c);      // move the player (same place on the planet) into another chart
    void globe_go_home();      // ... into home's chart (before anything sets home coordinates)
    glm::dvec3 globe_planet_pos(glm::vec3 p) const;      // a chart position in the planet frame (m from the centre)
    void rocket_toggle_camera();
    void place_launch_site();
    void init_rocket_meshes();
    void destroy_rocket();
    void tick_rocket(float dt);
    bool rocket_button_in_reach() const;
    bool rocket_press_button();
    bool rocket_view(glm::dvec3 pos, glm::vec3 axis, glm::vec3 eye, glm::mat4& model, float& scale, glm::vec3* rel_out = nullptr) const;
    void draw_rocket(VkCommandBuffer cmd, const glm::mat4& vp, const glm::mat4& prev_vp, bool depth_only, VkPipelineLayout shadow_layout);
    void rocket_build_fx(glm::vec3 eye, float px_ang, std::vector<RocketFxStrip>& strips, std::vector<RocketFxFlash>& flashes) const;
    void draw_rocket_hud();
    void      bus_lights(std::vector<glm::vec4>& out) const;
    void      bus_place(const std::vector<npc::View>& views, float dt);
    glm::mat4 bus_body_frame(glm::vec3 pos, float yaw, bool on_wheels) const;      // its frame as drawn (on its four wheels' ground)
    void      bus_parts(std::vector<const CastleMeshGpu*>& out) const;
    void      rocket_net_event(const net::Event& e);      // (rocket.cpp) another player's launch: the count, the flight's time
    void      rocket_net_send();      // (rocket.cpp) ours, to the others: on the button, then every 2 s while it counts or flies
};

} // namespace vibe
