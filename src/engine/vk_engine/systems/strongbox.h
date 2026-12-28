#pragma once
// What the engine asks of a level's own code here, and what it gets without one: the city's is levels/city/code/strongbox_city.h
// (how it gets here: engine/level_code.h). What only that code needs goes there, not in this file.
#include "engine/vk_engine.h"

namespace vibe {

using StrongboxSys = VulkanEngine::Sys<struct StrongboxSysTag>;

template<> struct VulkanEngine::Sys<StrongboxSysTag> : SysBase {
    using SysBase::SysBase;

    virtual void strongbox_tick(float) {}
    virtual void strongbox_destroy() {}
    virtual bool strongbox_use() { return false; }
    virtual bool strongbox_busy() const { return false; }      // the camera is over it, or on its way there or back
    virtual float strongbox_look() const { return 0.0f; }      // 0 his own eyes .. 1 over the box
    virtual void strongbox_walk_away() {}      // he pushes a movement key
    virtual bool strongbox_view(glm::vec3&, glm::mat4&, float&) const { return false; }
    virtual void strongbox_parts(std::vector<const CastleMeshGpu*>&) const {}
    virtual uint64_t strongbox_signature() const { return 0; }
    virtual void strongbox_draw(VkCommandBuffer, const glm::mat4&) {}      // the pistol in it
    virtual void strongbox_hud() {}
    virtual void strongbox_lights() {}      // (lights.cpp) the old cabin's lantern, and the lamp over the open box
};

} // namespace vibe
