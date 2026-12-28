#pragma once
// What the engine asks of a level's own code here, and what it gets without one: the city's is levels/city/code/airfield_city.h
// (how it gets here: engine/level_code.h). What only that code needs goes there, not in this file.
#include "engine/vk_engine.h"

namespace vibe {

using AirfieldSys = VulkanEngine::Sys<struct AirfieldSysTag>;

template<> struct VulkanEngine::Sys<AirfieldSysTag> : SysBase {
    using SysBase::SysBase;

    virtual void airfield_init() {}
    virtual void airfield_site_search(const std::function<float(float, float)>&, float) {}      // (world.cpp, VIBE_AIRFIELD_SEARCH=1) where the field could go
    virtual void airfield_poll() {}
    virtual void airfield_destroy() {}
    virtual void airfield_lamps_near(glm::vec3, float, std::vector<glm::vec3>&) const {}
    virtual void airfield_jets_tick(float) {}
    virtual bool airfield_take_home(SpacejetFlight&) { return false; }
    // (world_render.cpp, in the aircraft's draw: its landing gear, for one of the field's, while it is not up)
    virtual void airfield_draw_jet_gear(VkCommandBuffer, const SpacejetFlight&, const glm::mat4&, const glm::mat4&, const glm::mat4&, const glm::mat4&) {}
    virtual void airfield_jet_parts(std::vector<const CastleMeshGpu*>&) const {}
    virtual uint64_t airfield_jet_signature() const { return 0; }      // (rt.cpp: the ray-tracing structure is built again while an aircraft is drawn as parts)
    // (seg: a ribbon from, to, width, alpha, colour, kind; blob: a round soft puff of flame - its middle, radius, colour x strength)
    virtual void airfield_jet_fx(const std::function<void(glm::vec3, glm::vec3, float, float, glm::vec3, int)>&, const std::function<void(glm::vec3, float, glm::vec3)>&, float) {}
    virtual void airfield_exhaust_lights(std::vector<glm::vec4>&) const {}      // (descriptors.cpp: the flames light the runway - pairs: position + radius, colour x strength)
    virtual void airfield_heat_sources(std::vector<glm::vec4>&, glm::vec3) const {}
    virtual void airfield_fly(SpacejetFlight&, float) {}
    // THE AIRCRAFT A PLAYER FLIES (vk_engine/pilot.cpp; the flight model: engine/flight_model.h). The first
    // stands of the airfield hold flyable aircraft (airfield_flyable_place, airfield.cpp: kept out of the
    // parked model); E at one boards it, the flight model flies it, the cockpit (assets/aircraft/
    // cockpit.mesh) is drawn from the pilot's eye, the HUD over it; its states go to the other machines.
    virtual bool airfield_flyable_place(int, glm::vec3&, glm::vec3&, float&) const { return false; }      // (airfield.cpp)
    virtual int airfield_flyable_count() const { return 0; }
    virtual void gliders_tick(float) {}      // (levels/city/code/gliders.cpp)
    virtual void gliders_destroy() {}
};

} // namespace vibe
