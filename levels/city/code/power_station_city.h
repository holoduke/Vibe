#pragma once
// The city's own code behind the engine's PowerStationSys (engine/vk_engine/systems/power_station.h: what each function is asked): power_station.cpp, quarry.cpp, station_detail.cpp.
#include "engine/vk_engine/systems/power_station.h"

namespace vibe {
using PowerStationCity = VulkanEngine::Sys<struct PowerStationCityTag>;

template<> struct VulkanEngine::Sys<PowerStationCityTag> final : PowerStationSys {      // (a member of the engine: it may use its private parts)
    using PowerStationSys::PowerStationSys;

    void stdet_init() override;
    void stdet_poll() override;
    void stdet_destroy() override;
    bool stdet_juke_in_reach() const;
    bool stdet_use() override;
    void stdet_hud() override;
    void juke_told(uint32_t start_ms, int rec) override;
    void juke_now(uint32_t& start_ms, int& rec) override;
    void quarry_init() override;
    void quarry_destroy() override;
    void quarry_tick(float dt, float fast) override;
    void quarry_views(std::vector<npc::View>& views) override;
    void quarry_place_loads() override;
    void quarry_obstacles(std::vector<npc::Obstacle>& obs) const override;
    void power_init() override;
    void power_poll() override;
    void power_parts(std::vector<const CastleMeshGpu*>& out) const override;
    void power_destroy() override;
    void power_lamps_near(glm::vec3 eye, float reach, std::vector<glm::vec3>& out) const override;
    void power_fx(glm::vec3 eye, float night, float now, float px_ang, const std::function<void(glm::vec3, float, float, float, glm::vec3)>& glow, const std::function<void(const std::vector<glm::vec3>&, const std::vector<float>&, const std::vector<float>&, glm::vec3)>& wire, const std::function<void(glm::vec3, float, float, float, float, float, float, float)>& steam) override;
};
} // namespace vibe
