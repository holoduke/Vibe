#pragma once
// The city's own code behind the engine's PartySys (engine/vk_engine/systems/party.h: what each function is asked): party_centre.cpp.
#include "engine/vk_engine/systems/party.h"

namespace vibe {
using PartyCity = VulkanEngine::Sys<struct PartyCityTag>;

template<> struct VulkanEngine::Sys<PartyCityTag> final : PartySys {      // (a member of the engine: it may use its private parts)
    using PartySys::PartySys;

    void party_tick(float dt) override;
    void party_people_views(std::vector<npc::View>& views, float dt) override;
    void party_parts(std::vector<const CastleMeshGpu*>& out) const override;
    void party_destroy() override;
    bool party_use() override;
    void party_hud() override;
    double party_beats() const override;
    party::dj::Now party_dj_now() const override;
    bool party_dancing() const override;
    PlayerDance party_player_dance() const override;
    PlayerBowl party_player_bowl() const override;
    void party_steer(game::PlayerInput& pin, float dt) override;
    void party_bowler_size(int id, glm::vec3 own, const bowler_grip::Grip& grip) override;
    uint8_t party_dance_net() const override;
    PlayerDance party_dance_of(uint8_t dance, uint32_t who) const override;
    bool party_dressed(int id) const override;
    bool party_indoors() const override;
    bool party_sealed() const override;
    bool party_crowd() const override;
    void party_at_doors(const std::function<void(glm::vec3 pos, glm::vec3 velocity)>& each) const override;
    void party_frighten(glm::vec3 at) override;
    void party_lights_add_all(glm::vec3 eye, float night) const override;
    void party_centre_fx(glm::vec3 eye, const std::function<void(glm::vec3, glm::vec3, float, float, float, float, glm::vec3)>& beam, const std::function<void(glm::vec3, float, glm::vec3)>& blob) const override;
    float party_cellar_lamps(const glm::vec3& at) const override;
    glm::mat4 player_ball(const PlayerBowl& b, bool first_person) const;      // the ball in his hand, in the world: where, and how it is turned
};
} // namespace vibe
