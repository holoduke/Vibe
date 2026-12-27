#pragma once
// places/airfield.cpp, places/gliders.cpp: a system of the engine (engine/systems.h). New functions and variables of it go here.
#include "engine/vk_engine.h"

namespace vibe {

using AirfieldSys = VulkanEngine::Sys<struct AirfieldSysTag>;

template<> struct VulkanEngine::Sys<AirfieldSysTag> : SysBase {
    using SysBase::SysBase;

    void      airfield_init();
    void      airfield_poll();
    void      airfield_parts(std::vector<const CastleMeshGpu*>& out) const;
    void      airfield_destroy();
    void      airfield_lamps_near(glm::vec3 eye, float reach, std::vector<glm::vec3>& out) const;
    void      airfield_jets_tick(float dt);
    bool      airfield_take_home(SpacejetFlight& f);
    // (world_render.cpp, in the aircraft's draw: its landing gear, for one of the field's, while it is not up)
    void      airfield_draw_jet_gear(VkCommandBuffer cmd, const SpacejetFlight& f, const glm::mat4& vp, const glm::mat4& prev_vp, const glm::mat4& model, const glm::mat4& prev_model);
    void      airfield_jet_parts_make();
    void      airfield_jet_state(SpacejetFlight& f, float dt);
    void      airfield_jet_instances();
    void      airfield_jet_parts(std::vector<const CastleMeshGpu*>& out) const;
    uint64_t  airfield_jet_signature() const;      // (rt.cpp: the ray-tracing structure is built again while an aircraft is drawn as parts)
    glm::mat4 airfield_gear_xf(const SpacejetFlight& f, int kind, int leg, float S, bool with_body) const;
    glm::mat4 airfield_body_xf(const SpacejetFlight& f, float S) const;
    // (seg: a ribbon from, to, width, alpha, colour, kind; blob: a round soft puff of flame - its middle, radius, colour x strength)
    void      airfield_jet_fx(const std::function<void(glm::vec3, glm::vec3, float, float, glm::vec3, int)>& seg,
                              const std::function<void(glm::vec3, float, glm::vec3)>& blob, float now);
    void      airfield_exhaust_lights(std::vector<glm::vec4>& out) const;      // (descriptors.cpp: the flames light the runway - pairs: position + radius, colour x strength)
    void      airfield_heat_sources(std::vector<glm::vec4>& out, glm::vec3 eye) const;
    void      airfield_fly(SpacejetFlight& f, float dt);
    // THE AIRCRAFT A PLAYER FLIES (vk_engine/pilot.cpp; the flight model: engine/flight_model.h). The first
    // stands of the airfield hold flyable aircraft (airfield_flyable_place, airfield.cpp: kept out of the
    // parked model); E at one boards it, the flight model flies it, the cockpit (assets/aircraft/
    // cockpit.mesh) is drawn from the pilot's eye, the HUD over it; its states go to the other machines.
    bool      airfield_flyable_place(int stand, glm::vec3& pos, glm::vec3& fwd, float& gear_h) const;      // (airfield.cpp)
    int       airfield_flyable_count() const;
    void      gliders_tick(float dt);      // (places/gliders.cpp)
    void      gliders_destroy();
};

} // namespace vibe
