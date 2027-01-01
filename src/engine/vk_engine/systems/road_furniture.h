#pragma once
// places/highway_field.cpp, places/highway_furniture.cpp, places/roadside_break.cpp, places/signals.cpp, places/power_lines.cpp, places/bridges.cpp: a system of the engine (engine/systems.h). New functions and variables of it go here.
#include "engine/vk_engine.h"

namespace vibe {

using RoadFurnitureSys = VulkanEngine::Sys<struct RoadFurnitureSysTag>;

template<> struct VulkanEngine::Sys<RoadFurnitureSysTag> : SysBase {
    using SysBase::SysBase;

    void      place_bridges();      // (bridges.cpp)
    void rbreak_tick(float dt);      // cars that strike things, the loose pieces (from hw_objects_poll)
    bool rbreak_bolt(glm::vec3 a, glm::vec3 seg, float& t_best, uint8_t* mat, float scale, const roadside::stops::Hit& hit);
    void shelter_trace(glm::vec3 from, glm::vec3 step, roadside::stops::Hit& hit) const;
    bool shelter_pose(uint32_t id, glm::mat4& world) const;
    void rbreak_blast(glm::vec3 pos, float radius);      // a blast throws down what stands near it (fx.cpp spawn_explosion)
    void rbreak_parts(std::vector<const CastleMeshGpu*>& out) const;      // the loose pieces, drawn and traced (castle_mesh.cpp mesh_parts_now)
    void rbreak_told(uint32_t to, const float* a, const float* b, float v, uint32_t from);      // another machine's Event PropBreak (multiplayer.cpp)
    void rbreak_join_collect(join_state::Extra& x) const;      // what fell or went dark this session, for a late joiner (multiplayer.cpp)
    void rbreak_join_apply(const join_state::Extra& x);      // (a late joiner: the host's word of it)
    void rbreak_destroy();
    void hw_chunk_remake(int id);      // a roadside chunk made (again): highway_furniture.cpp
    // The highways' field (highway_field.cpp): baked round the camera, uploaded with the frame.
    void      hw_poll();
    void      record_hw_upload(VkCommandBuffer cmd, uint32_t slot);
    void      hw_shutdown();
    void      hw_shift(glm::dvec2 s);      // the field's window after a shift by whole tiles (old = new + s): moved, not baked again
    // What stands beside a highway (highway_furniture.cpp): streamed - a stretch's objects are
    // made when the camera comes near and freed when it has left.
    void      hw_objects_poll();
    void      hw_objects_destroy();
    void      power_lines_init();
    void      power_lines_poll();
    void      power_lines_fx(glm::vec3 eye, float night, float now, float px_ang, const std::function<void(glm::vec3, float, float, float, glm::vec3)>& glow,
                             const std::function<void(const std::vector<glm::vec3>&, const std::vector<float>&, const std::vector<float>&, glm::vec3)>& wire);
    bool      power_wire_hit(glm::vec3 p, float r) const;      // (pilot.cpp) an aircraft against the conductors
    void      power_map(std::vector<uint8_t>& img, int W, int H, float x0, float z0, float mpp) const;      // (world.cpp VIBE_DUMP_MAP)
    // traffic lights (signals.cpp): the model, the junction's clock, the red lights' bars for every vehicle system
    void      signals_setup();
    void      signals_tick(float dt);
    void      signals_space(npc::VehicleSpace& V);
    void      signals_obstacles(std::vector<npc::Obstacle>& obs) const;
    void      signals_parts(std::vector<const CastleMeshGpu*>& out) const;
    void      hw_rail_boxes(glm::vec3 at, float reach, std::vector<PhysOrientedBox>& out, bool shelters=true) const;
    void      hw_bars(glm::vec3 at, float reach, std::vector<game::Bar>& out) const;      // the rails and low walls along the roads, for whoever is on foot (game/vault.h Bar)
    const std::vector<game::Bar>& bars_near(glm::vec3 at);      // ... round the player: looked up again when he has gone a metre
    void      hw_lamps_near(glm::vec3 eye, float reach, std::vector<glm::vec3>& out) const;      // the road's street lamps (highway_furniture.cpp)
    void      hw_pole_boxes(glm::vec3 at, float reach, std::vector<PhysOrientedBox>& out) const;
    void      hw_objects_shift(glm::dvec2 s);      // after a shift by whole tiles (old = new + s): the parts are moved, in the same step
};

} // namespace vibe
