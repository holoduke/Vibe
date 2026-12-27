#pragma once
// vehicles/car_lights_fx.cpp, car_lamps.cpp: a system of the engine (engine/systems.h). New functions and variables of it go here.
#include "engine/vk_engine.h"

namespace vibe {

using CarLampsSys = VulkanEngine::Sys<struct CarLampsSysTag>;

template<> struct VulkanEngine::Sys<CarLampsSysTag> : SysBase {
    using SysBase::SysBase;

    // Hot air for the shimmer: [2i] xyz centre, w radius (m); [2i+1] strength, rise (m/s),
    // height / width, pattern scale (1/m). Running cars' exhausts (jeep.cpp). Returns whether
    // the camera is in a car's cabin.
    bool jeep_heat_sources(std::vector<glm::vec4>& out, glm::vec3 eye) const;
    bool      pilot_landing_light(glm::vec4& pos, glm::vec4& dir, glm::vec4& col) const;
    void      pilot_nav_lights(std::vector<glm::vec4>& out) const;
    void      jeep_marks(JeepState& J, float dt);
    void      jeep_fx(std::vector<Vertex>& marks, std::vector<Vertex>& puffs, std::vector<Vertex>& glow, glm::vec3 eye, glm::vec3 cam_right, glm::vec3 cam_up);
    bool      jeep_headlights(glm::vec4& pos, glm::vec4& dir, glm::vec4& col) const;      // a car's beam, as the torch's uniforms (descriptors.cpp)   // tyre marks and smoke (fx.cpp)
    bool      cars_need_lights() const;      // (jeep.cpp) evening or night: a car that drives has its lights on
    // A car's lamps as sections (vk_engine/car_lamps.cpp; the rule: engine/car_lamps.h): the model's lamp groups read,
    // each section's emissive from what the car does, the glare per lit cluster, hazard lights after a crash.
    void      car_lamps_scan(JeepState& J, std::vector<game::MeshGroup>& groups);
    glm::vec4 car_lamp_emissive(const JeepState& J, uint8_t section) const;
    void      car_lamps_tick(float dt);
    void      car_lamps_hazard(JeepState& J, float seconds);
    void      car_lamps_glare(std::vector<Vertex>& glow, glm::vec3 eye, glm::vec3 cam_right, glm::vec3 cam_up, float day_k);
    void      jeep_grass_press(glm::vec4 out[4]) const;      // the cars the grass lies down under (scene UBO car_press)
    void      jeep_snow_fill(glm::vec4 out[16]) const;      // the snow each car still carries (scene UBO car_snow)
    void      cars_snow_tick(float dt);      // snow blown off the cars that drive, settling on those that stand
};

} // namespace vibe
