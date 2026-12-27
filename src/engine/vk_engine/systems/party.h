#pragma once
// places/party_centre.cpp: a system of the engine (engine/systems.h). New functions and variables of it go here.
#include "engine/vk_engine.h"

namespace vibe {

using PartySys = VulkanEngine::Sys<struct PartySysTag>;

template<> struct VulkanEngine::Sys<PartySysTag> : SysBase {
    using SysBase::SysBase;

    // THE PARTY CENTRE (places/party_centre.cpp)
    void      party_tick(float dt);
    void      party_people_views(std::vector<npc::View>& views, float dt);
    void      party_parts(std::vector<const CastleMeshGpu*>& out) const;
    void      party_destroy();
    bool      party_use();
    void      party_hud();
};

} // namespace vibe
