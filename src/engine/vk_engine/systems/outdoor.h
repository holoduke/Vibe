#pragma once
// places/outdoor.cpp, places/weather_shelter.cpp: a system of the engine (engine/systems.h). New functions and variables of it go here.
#include "engine/vk_engine.h"

namespace vibe {

using OutdoorSys = VulkanEngine::Sys<struct OutdoorSysTag>;

template<> struct VulkanEngine::Sys<OutdoorSysTag> : SysBase {
    using SysBase::SysBase;

    void  weather_shelter_init();      // the shelter map round the player (weather_shelter.cpp): with the scene set
    glm::vec4 weather_shelter_window() const;
    void  weather_shelter_dispatch(VkCommandBuffer cmd);
    void  weather_shelter_destroy();
    void      outdoor_cloth(void* part, glm::vec3 cloth, float share) const;
    void      outdoor_tick(float dt);
    void      outdoor_parts(std::vector<const CastleMeshGpu*>& out) const;
    void      outdoor_lamps(glm::vec3 eye, float night) const;
    void      outdoor_glows(glm::vec3 eye, float night, const std::function<void(glm::vec3, float, float, float, glm::vec3)>& glow) const;
    void      outdoor_people(std::vector<npc::View>& views);
    int       outdoor_hands(const npc::View& v, glm::vec3 (&grip)[2], glm::vec3 (&fingers)[2], glm::vec3 (&palm)[2], glm::vec3& look) const;
    void      outdoor_destroy();
    void      outdoor_model(void* model, float away);      // (OutdoorState::Model: read, made, given back by the eye's distance)
    void      outdoor_model_free(void* model);
    float     outdoor_night() const;
    const char* outdoor_test(const char* kind, const char* own) const;      // (which test place is set for that kind in this frame)
    bool      outdoor_seen(glm::vec3 at, float radius) const;
    bool      outdoor_out(bool& on, bool& set, bool want, glm::vec3 at, float radius, float speck) const;
    void      shelters_near(glm::vec3 eye, float reach, std::vector<Shelter>& out, size_t max_n) const;      // (places/weather_shelter.cpp) the roofs within `reach` of the eye, nearest first
};

} // namespace vibe
