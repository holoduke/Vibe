#pragma once
// The city's own code behind the engine's AirfieldSys (engine/vk_engine/systems/airfield.h: what each function is asked): airfield.cpp, gliders.cpp.
#include "engine/vk_engine/systems/airfield.h"

namespace vibe {
using AirfieldCity = VulkanEngine::Sys<struct AirfieldCityTag>;

template<> struct VulkanEngine::Sys<AirfieldCityTag> final : AirfieldSys {      // (a member of the engine: it may use its private parts)
    using AirfieldSys::AirfieldSys;

    void airfield_init() override;
    void airfield_site_search(const std::function<float(float, float)>& ground, float water_level) override;
    void airfield_poll() override;
    void airfield_destroy() override;
    void airfield_lamps_near(glm::vec3 eye, float reach, std::vector<glm::vec3>& out) const override;
    void airfield_jets_tick(float dt) override;
    bool airfield_take_home(SpacejetFlight& f) override;
    void airfield_draw_jet_gear(VkCommandBuffer cmd, const SpacejetFlight& f, const glm::mat4& vp, const glm::mat4& prev_vp, const glm::mat4& model, const glm::mat4& prev_model) override;
    void airfield_jet_parts_make();
    void airfield_jet_state(SpacejetFlight& f, float dt);
    void airfield_jet_instances();
    void airfield_jet_parts(std::vector<const CastleMeshGpu*>& out) const override;
    uint64_t airfield_jet_signature() const override;
    glm::mat4 airfield_gear_xf(const SpacejetFlight& f, int kind, int leg, float S, bool with_body) const;
    glm::mat4 airfield_body_xf(const SpacejetFlight& f, float S) const;
    void airfield_jet_fx(const std::function<void(glm::vec3, glm::vec3, float, float, glm::vec3, int)>& seg, const std::function<void(glm::vec3, float, glm::vec3)>& blob, float now) override;
    void airfield_exhaust_lights(std::vector<glm::vec4>& out) const override;
    void airfield_heat_sources(std::vector<glm::vec4>& out, glm::vec3 eye) const override;
    void airfield_fly(SpacejetFlight& f, float dt) override;
    bool airfield_flyable_place(int stand, glm::vec3& pos, glm::vec3& fwd, float& gear_h) const override;
    int airfield_flyable_count() const override;
    void gliders_tick(float dt) override;
    void gliders_destroy() override;
};
} // namespace vibe
