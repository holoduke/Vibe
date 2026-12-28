#pragma once
// The city's own code behind the engine's StrongboxSys (engine/vk_engine/systems/strongbox.h: what each function is asked): strongbox.cpp.
#include "engine/vk_engine/systems/strongbox.h"

namespace vibe {
using StrongboxCity = VulkanEngine::Sys<struct StrongboxCityTag>;

template<> struct VulkanEngine::Sys<StrongboxCityTag> final : StrongboxSys {      // (a member of the engine: it may use its private parts)
    using StrongboxSys::StrongboxSys;

    void strongbox_tick(float dt) override;
    void strongbox_destroy() override;
    bool strongbox_use() override;
    bool strongbox_busy() const override;
    float strongbox_look() const override;
    void strongbox_walk_away() override;
    bool strongbox_view(glm::vec3& eye, glm::mat4& view, float& fov) const override;
    void strongbox_parts(std::vector<const CastleMeshGpu*>& out) const override;
    uint64_t strongbox_signature() const override;
    void strongbox_draw(VkCommandBuffer cmd, const glm::mat4& vp) override;
    void strongbox_hud() override;
    void strongbox_lights() override;
};
} // namespace vibe
