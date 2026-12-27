#pragma once
// net/multiplayer.cpp, net/net_audit.cpp: a system of the engine (engine/systems.h). New functions and variables of it go here.
#include "engine/vk_engine.h"

namespace vibe {

using MultiplayerSys = VulkanEngine::Sys<struct MultiplayerSysTag>;

template<> struct VulkanEngine::Sys<MultiplayerSysTag> : SysBase {
    using SysBase::SysBase;

    void mp_init();
    void mp_shutdown();
    void mp_update(float dt);      // network + events (main loop)
    void net_audit(float dt);      // (mp_update) VIBE_LOG_NET: what this machine shows of every shared system, once a second (net_audit.cpp)
    void mp_pose_avatars(float dt);      // after the local body was posed (frame.cpp)
    void mp_on_local_fire(glm::vec3 origin, glm::vec3 dir, bool rifle);
    bool mp_bolt_hits(glm::vec3 a, glm::vec3 b, glm::vec3& hit);
    void mp_feed(const std::string& line);
    void mp_hud();
    void mp_sync_world(float dt);      // weather + clock: the same on every machine
    void mp_world_swap_own();      // save_settings: a client's own weather + clock in place while the file is written (twice: back)
    void draw_remote_players(VkCommandBuffer cmd, const glm::mat4& vp);
};

} // namespace vibe
