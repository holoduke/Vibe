#pragma once
// people/taxi_world.cpp, people/works_world.cpp, people/vehicle_space_world.cpp, people/nav_glue.cpp: a system of the engine (engine/systems.h). New functions and variables of it go here.
#include "engine/vk_engine.h"

namespace vibe::npc::combat { struct Block; }
namespace vibe {

using TownWorkSys = VulkanEngine::Sys<struct TownWorkSysTag>;

template<> struct VulkanEngine::Sys<TownWorkSysTag> : SysBase {
    using SysBase::SysBase;

    // ---- One space for every vehicle (vehicle_space_world.cpp; npc/vehicle_space.h; its state is that file's). ----
    void vspace_tick(const std::vector<glm::vec3>& feet, const std::vector<glm::vec3>& eyes, const std::vector<glm::vec2>& eye_dirs);      // (npc_tick) the players in it, the systems given it
    void vspace_check();      // (npc_tick, after the systems stepped) VIBE_LOG_OVERLAP
    bool vspace_free(glm::vec3 pos, float yaw, float half_l, float half_w) const;      // a car put there would touch no vehicle and nobody on foot (spawns, parked cars)
    // NAVIGATION (people/nav_glue.cpp, src/nav; docs/ARCHITECTURE.md "Navigation"; its state is that file's): the navmesh
    // thread, fed the players, the tiles' ground, the packages' bakes and the obstacles; the host's (or a game alone).
    void nav_tick(float dt);      // (npc_tick) feed it, the debug view's snapshot, its log
    void nav_debug_draw();      // (the HUD's pass) VIBE_NAV_DEBUG: the mesh, the paths, cover
    void standing_cars(glm::vec3 c, float r, std::vector<npc::combat::Block>& out);      // every car that stands within r: the traffic's, the players', the parked ones
    void cover_spots(glm::vec3 c, float r, std::vector<npc::CoverPoint>& out);      // places to hide within r: walls, cars, trees
    npc::NavQuery* nav_query();      // the navmesh's queries (null: none yet) - the fight's, the people's
    void      works_tick(float dt, float fast);      // (npc_tick) the teams: made, fed the holes in the roads, stepped, sent; what they do to the ground
    void      works_views(std::vector<npc::View>& views);      // (npc_tick) their vehicles and crews after the quarry's views
    void      works_place();      // (npc_tick) the roller, the tipping body, cones, tools, the fill, the patches
    void      works_obstacles(std::vector<npc::Obstacle>& obs) const;      // (jeep.cpp) the traffic keeps clear of them
    const void* works_tipper(int team, float& tip, float& load) const;      // (quarry.cpp quarry_place_loads) the model lent to a team's tipper (a JeepState), its body and load
    // THE AIRCRAFT THAT TAXI (vk_engine/taxi_world.cpp; the sim: npc/taxi.h)
    void      taxi_tick(float dt);      // (tick_spacejet) the sim's step, its aircraft as flights
    void      taxi_fly(SpacejetFlight& f, float dt);      // (spacejets.cpp's loop, mode Taxi) one aircraft's pose from the sim
    bool      taxi_runway_held() const;      // one of them has the runway (airfield.cpp: the field's own jets wait)
    void      taxi_light_blobs(const std::function<void(glm::vec3, float, glm::vec3)>& blob, float now) const;      // (airfield_jet_fx) beacon, navigation lights, strobes, the taxi light's lamp
    void      taxi_glow_lights(std::vector<glm::vec4>& out) const;      // (airfield_exhaust_lights) ... as lights on what is round them
    bool      taxi_spot_light(glm::vec4& pos, glm::vec4& dir, glm::vec4& col) const;      // (descriptors.cpp) the nearest one's taxi / landing light after dusk, in the torch's slot
};

} // namespace vibe
