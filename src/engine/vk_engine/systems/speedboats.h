#pragma once
// vehicles/speedboat.cpp: a system of the engine (engine/systems.h). New functions and variables of it go here.
#include "engine/vk_engine.h"

namespace vibe {

using SpeedboatsSys = VulkanEngine::Sys<struct SpeedboatsSysTag>;

template<> struct VulkanEngine::Sys<SpeedboatsSysTag> : SysBase {
    using SysBase::SysBase;

    bool      boat_use();      // E: aboard the boat at hand, or ashore
    bool      boat_driving() const;      // this player is at a boat's wheel
    bool      boat_cockpit() const;      // ... and sees from there
    float     boat_fov_extra() const;
    void      boat_load();
    void      boat_unload();      // ... and gives it back when nobody is near one
    void      boats_destroy();
    void      boat_tick(InputFrame& in, float dt);      // the controls (before the simulation)
    void      boat_physics(float dt);      // one fixed step
    void      boat_after(float dt);      // the pose drawn, the camera, the spray, the sound
    void      boat_parts(std::vector<const CastleMeshGpu*>& out) const;
    bool      boat_seat(uint32_t player, glm::mat4& hip, glm::vec3& hand_l, glm::vec3& hand_r, float& legs, anim::SeatExtras* more) const;      // (player 0: this one)
    void      boat_player_colliders(std::vector<collision::AABB>& out) const;
    void      boat_net_send(float dt);
    void      boat_net_take(const net::PlaneState& s, uint32_t from);
    void      boat_hud();
};

} // namespace vibe
