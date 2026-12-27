#pragma once
// vehicles/aa.cpp, vehicles/air_combat.cpp: a system of the engine (engine/systems.h). New functions and variables of it go here.
#include "engine/vk_engine.h"

namespace vibe {

using AirDefenceSys = VulkanEngine::Sys<struct AirDefenceSysTag>;

template<> struct VulkanEngine::Sys<AirDefenceSysTag> : SysBase {
    using SysBase::SysBase;

    void tick_sam(float dt);
    glm::mat4 sam_missile_model(glm::vec3 pos, glm::vec3 dir) const;
    void place_aa_vehicles();      // (vehicles/aa.cpp: from the package castle_grounds' `aa` marks)
    void init_aa_meshes();
    void destroy_aa();
    void tick_aa(float dt);
    void aa_part_models(const AaVehicle& v, bool prev, glm::mat4 out[4]) const;
    void draw_aa(VkCommandBuffer cmd, const glm::mat4& vp, const glm::mat4& prev_vp,
                 const Frustum& fr, bool depth_only, VkPipelineLayout shadow_layout);
    // THE FLOWN AIRCRAFT'S SYSTEMS AND WEAPONS (vehicles/air_combat.cpp, its state file-local there; the numbers:
    // engine/air_weapons.h): gear, flaps, afterburner, the controller, the gun, bombs, flares, damage; the
    // anti-aircraft fire at it and the missile warning; all on the network (net::Event::Air).
    void      air_input(InputFrame& in, SpacejetFlight& f, float dt);      // (pilot_tick) keys and the controller
    void      air_airframe(SpacejetFlight& f, flight::Airframe& a);      // (pilot_fly) damage, flaps, the gear's travel into the step
    void      air_after_fly(SpacejetFlight& f, float dt);      // (pilot_fly) a belly's scrape; shot down
    void      air_tick(float dt);      // (tick_aa) rounds, bombs, missiles, the AA sites, the network
    void      air_fx(const std::function<void(glm::vec3, glm::vec3, float, float, float, glm::vec3, int)>& seg,
                     const std::function<void(glm::vec3, float, float, glm::vec3)>& pt, float now);      // (fx.cpp) tracers, smoke
    void      air_hud();      // (pilot_hud) weapons, warnings, the red flash
    void      air_net_event(const net::Event& e);      // (multiplayer.cpp)
    void      air_join_collect(join_state::Extra& x) const;      // the AA vehicles destroyed, the aircraft's damage, for a late joiner (multiplayer.cpp)
    void      air_join_apply(const join_state::Extra& x);
    bool      air_aa_target(const SpacejetFlight& f, bool missile) const;      // (aa.cpp) may the AA fire at this players' aircraft
    bool      air_aa_off(const AaVehicle& v) const;      // (aa.cpp) this AA vehicle was destroyed
    bool      air_round_hit(SpacejetFlight& f, glm::vec3 a, glm::vec3 b);      // (aa.cpp) an AA round's way against a players' aircraft
    void      air_sam_launched(SamMissile& s, const AaVehicle& v, int rail);      // (aa.cpp) a launcher fired at a players' aircraft
    bool      air_missile(SamMissile& s, float dt);      // (aa.cpp tick_sam) a missile at a players' aircraft: moved there
    bool      air_test_cam(glm::vec3& eye, glm::vec3& look);      // (pilot.cpp, VIBE_TEST_AIR w) the test camera
};

} // namespace vibe
