#pragma once
// render/gun_rt.cpp: a system of the engine (engine/systems.h) - the guns people hold, in the ray-traced scene. Until
// 2027-01-02 they were drawn only: an officer who aimed, and the player himself, threw the shadow of empty hands.
#include "engine/vk_engine.h"
#include "engine/mesh.h"

#include <glm/glm.hpp>

#include <vector>

namespace vibe {

using GunRtSys = VulkanEngine::Sys<struct GunRtSysTag>;

template<> struct VulkanEngine::Sys<GunRtSysTag> : SysBase {
    using SysBase::SysBase;
    // (props.cpp init_viewmodel) weapon number `slot` (weapon_: 0 the laser, 2 the rifle, 3 the pistol, 4 the double barrel): its
    // parts as drawn, all with the same `root` in the frame of who holds it. One structure, built once, never changed.
    void add(int slot, const std::vector<const Mesh*>& parts, const glm::mat4& root);
    void destroy();
    // (render/body_rt.cpp) The guns of the people who have a traced copy this frame: `own` the player's, else `who`'s.
    void begin() { held.clear(); }
    void hold(const MpAvatar* who, bool own, bool npc);

    struct Held { glm::mat4 model{1.0f}, prev{1.0f}; VkDeviceAddress blas = 0; };
    std::vector<Held> held;      // this frame's, for the TLAS (render/rt.cpp)

private:
    struct Gun {
        VkAccelerationStructureKHR as = VK_NULL_HANDLE;
        VkBuffer buf = VK_NULL_HANDLE;
        VmaAllocation alloc = nullptr;
        VkDeviceAddress addr = 0;
        glm::mat4 root{1.0f};
    } gun_[5];
    glm::mat4 own_prev_{1.0f};
    uint64_t  own_frame_ = ~uint64_t(0) - 1u;
};

} // namespace vibe
