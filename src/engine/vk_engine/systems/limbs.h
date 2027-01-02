#pragma once
// people/limb_guard.cpp, people/sway_people.cpp: a system of the engine (engine/systems.h). New functions and variables of it go here.
#include "engine/vk_engine.h"

namespace vibe {

using LimbsSys = VulkanEngine::Sys<struct LimbsSysTag>;

template<> struct VulkanEngine::Sys<LimbsSysTag> : SysBase {
    using SysBase::SysBase;

    void init_limb_guard();
    void destroy_limb_guard();
    void limb_guard_apply(std::vector<glm::vec3>& joints, int build, const anim::limb::World* world);
    void limb_guard_forget();
    void limb_guard_expect(const void* key);      // (a pose about to be guarded on a job thread: its memory of the last correction is there)
    float limb_guard_weight(glm::vec3 centre) const;      // somebody whose middle is there: near and seen 1, fading out from 25 to 30 m, else 0
    void sway_init();
    void sway_shutdown();
    bool sway_ctx(uint32_t key, int build, uint32_t person, uint8_t dress, const glm::mat4& model, float dt, bool near_eye, struct SwayCtx& out) const;
    void sway_rows(int build, std::vector<glm::vec4>& rows);
    float open_air(glm::vec3 feet) const;      // how much of the wind there is where somebody stands: 1 outside, next to none under a roof
};

} // namespace vibe
