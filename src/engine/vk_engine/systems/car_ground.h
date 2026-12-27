#pragma once
// vehicles/car_ground.cpp, vehicles/pebbles.cpp: a system of the engine (engine/systems.h). New functions and variables of it go here.
#include "engine/vk_engine.h"

namespace vibe {

using CarGroundSys = VulkanEngine::Sys<struct CarGroundSysTag>;

template<> struct VulkanEngine::Sys<CarGroundSysTag> : SysBase {
    using SysBase::SysBase;

    void      jeep_park(JeepState& J, glm::vec3 pos, float yaw);
    void      jeep_spawn();
    void      jeep_feed_world();
    float     people_ground(float x, float z) const;      // what a person's foot stands on at (x, z): the pads with their edges as they are seen (jeep.cpp)
    float     car_ground(float x, float z) const;      // what a car's wheel stands on at (x, z) (jeep.cpp)
    glm::mat4 car_on_ground(const JeepState& J, glm::vec3 pos, float yaw, glm::vec2* tilt = nullptr) const;      // a car laid on that ground under its four wheels
    void      car_settle(JeepState& J, glm::vec3 pos, float yaw);      // a car standing there on its four wheels, not simulated
    // Pebbles off the wheels (vk_engine/vehicles/pebbles.cpp; the maths: engine/pebbles.h): thrown by a wheel on loose
    // ground, simulated on the CPU and drawn as instanced stone meshes in the world pass. State private to that file.
    void init_pebbles();
    void destroy_pebbles();
    void pebbles_wheel(const void* car, int wheel, const pebbles::Wheel& w, int surf, bool dirt_road, glm::vec3 dust_col, float share, float dt);
    void pebbles_sim(float dt);
    void pebbles_sound(float dt);
    bool pebbles_draw(VkCommandBuffer cmd, const glm::mat4& vp, const glm::mat4& prev_vp);
    void pebbles_draw_fx(VkCommandBuffer cmd);      // (the flying ones again, over the dust: render_fx)
};

} // namespace vibe
