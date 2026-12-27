#pragma once
// places/strongbox.cpp: a system of the engine (engine/systems.h). New functions and variables of it go here.
#include "engine/vk_engine.h"

namespace vibe {

using StrongboxSys = VulkanEngine::Sys<struct StrongboxSysTag>;

template<> struct VulkanEngine::Sys<StrongboxSysTag> : SysBase {
    using SysBase::SysBase;

    void      strongbox_tick(float dt);
    void      strongbox_destroy();
    bool      strongbox_use();
    bool      strongbox_busy() const;      // the camera is over it, or on its way there or back
    float     strongbox_look() const;      // 0 his own eyes .. 1 over the box
    void      strongbox_walk_away();      // he pushes a movement key
    bool      strongbox_view(glm::vec3& eye, glm::mat4& view, float& fov) const;
    void      strongbox_parts(std::vector<const CastleMeshGpu*>& out) const;
    uint64_t  strongbox_signature() const;
    void      strongbox_draw(VkCommandBuffer cmd, const glm::mat4& vp);      // the pistol in it
    void      strongbox_hud();
};

} // namespace vibe
