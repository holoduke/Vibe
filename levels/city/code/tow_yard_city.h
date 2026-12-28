#pragma once
// The city's own code behind the engine's TowYardSys (engine/vk_engine/systems/tow_yard.h: what each function is asked): tow_yard.cpp.
#include "engine/vk_engine/systems/tow_yard.h"

namespace vibe {
using TowYardCity = VulkanEngine::Sys<struct TowYardCityTag>;

template<> struct VulkanEngine::Sys<TowYardCityTag> final : TowYardSys {      // (a member of the engine: it may use its private parts)
    using TowYardSys::TowYardSys;

    void tow_yard_scan(float dt, npc::Works& works, std::vector<uint32_t>& reported) override;
    bool tow_yard_winched(uint32_t wreck, int view) override;
    void tow_yard_delivered(uint32_t wreck) override;
    void tow_yard_feed(npc::Works& works) override;
    void tow_yard_note(uint32_t wreck, int view) override;
    void tow_yard_forget(uint32_t wreck, bool unseen) override;
    void tow_yard_set(uint32_t wreck, glm::vec3 pos, float yaw) override;
    void tow_yard_drop(uint32_t wreck) override;
    void tow_yard_hurry(size_t car) override;
    bool tow_yard_truck_spot(glm::vec3& pos, float& yaw) override;
    bool tow_yard_view(glm::vec3& eye, glm::vec3& at) override;
    bool yard_make(net::NpcCarTaken t, glm::vec4 at, const char* what);
};
} // namespace vibe
