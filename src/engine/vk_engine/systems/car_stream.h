#pragma once
// vehicles/car_models.cpp, vehicles/car_stream.cpp, vehicles/car_net.cpp, vehicles/traffic_cars.cpp: a system of the engine (engine/systems.h). New functions and variables of it go here.
#include "engine/vk_engine.h"

namespace vibe {

using CarStreamSys = VulkanEngine::Sys<struct CarStreamSysTag>;

template<> struct VulkanEngine::Sys<CarStreamSysTag> : SysBase {
    using SysBase::SysBase;

    bool stream_vehicle_parts(startup::FrameBudget& budget);
    void jeep_positions(std::vector<glm::vec3>& out) const;      // where the posed cars stand (grass_trail.cpp)
    JeepState* jeep_load(const std::string& dir, const std::string& json, const glm::vec3* paint = nullptr, const std::function<void(JeepState&)>& configure = {});
    CastleMeshGpu stage_vehicle_part(game::LevelMesh&& lm, int kind);
    std::shared_future<void> pack_vehicle_parts();
    bool vehicle_part_missing(const CastleMeshGpu& g) const;
    void show_vehicle_parts(std::vector<const CastleMeshGpu*>& out);
    void make_car_miniatures();
    bool vehicle_parts_ready(const JeepState& J) const;
    void show_car_miniatures(std::vector<uint8_t>& instead);
    void release_vehicle_parts(double now);
    float vehicle_zoom() const;
    void upload_vehicle_parts(const std::vector<uint32_t>& ids);
    void resolve_vehicle_part(CastleMeshGpu& g);
    void      prepare_vehicle_meshes();
    void      init_jeep();
    void      destroy_jeep();
    void      npc_car_add(const JeepState& kind);      // (jeep.cpp) one more car without physics of that kind in the pool lent to the NPC cars
    void      npc_cars_init();
    void      npc_cars_place(const std::vector<npc::View>& views, float dt, float sim_rate = 1.0f);
    bool      npc_car_seat(int agent, int seat, glm::mat4& hip, glm::vec3& hand_l, glm::vec3& hand_r, float& legs, anim::SeatExtras* more = nullptr) const;
    // Multiplayer: the cars this machine simulates are told to the others; theirs are drawn from what they tell (jeep.cpp).
    void      jeep_net_send(float dt);
    void      jeep_net_receive(float dt);
    static glm::mat4 jeep_wheel_from(const JeepState& J, const glm::mat4& body, int w, float steer, float susp, float roll);
};

} // namespace vibe
