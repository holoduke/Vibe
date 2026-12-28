#pragma once
// The city's own code behind the engine's StorySys (engine/vk_engine/systems/story.h: what each function is asked): story.cpp, lizard_skin.cpp.
#include "engine/vk_engine/systems/story.h"

namespace vibe {
using StoryCity = VulkanEngine::Sys<struct StoryCityTag>;

template<> struct VulkanEngine::Sys<StoryCityTag> final : StorySys {      // (a member of the engine: it may use its private parts)
    using StorySys::StorySys;

    bool story_start(const std::string& name) override;
    const char* story_refusal() const override;
    void story_stop(bool skipped) override;
    bool story_active() const override;
    void story_input(InputFrame& in, float dt) override;      // its keys (skip)
    void story_tick(float dt) override;
    void story_actors(float dt);
    void story_env() override;
    bool story_view(glm::vec3& eye, glm::mat4& view, float& fov) const override;
    bool story_cut_now() const override;
    float story_dof(float& focus, float& aperture, float& radius, float out_height) const override;
    float story_blur_reach() const override;
    void story_hud() override;
    void story_bus_views(std::vector<npc::View>& views) const override;
    void story_obstacles(std::vector<npc::Obstacle>& obs) const override;
    void story_parts(std::vector<const CastleMeshGpu*>& out) const override;
    void story_props_setup();
    void story_props_place();
    void story_lizard_skin(std::vector<CastleMeshGpu>* parts, const game::story::LizardPose& pose);      // (story/lizard_skin.cpp)
    float story_ground(float x, float z) const;
    glm::vec3 story_place(const game::story::Place& p) const;
    void story_people_views(std::vector<npc::View>& views) const override;
    bool story_player_seat(PlayerSeat& out) const override;
    void story_body_after_pose(float yaw) override;
    bool story_player_outfit(std::string_view& name) const override;
    bool story_player_look(float& yaw, float& pitch, float& w) const override;
    void story_bag_place(float yaw);      // (story.cpp) ... the bag's frame, after his pose
    bool story_player_carry(int& phase, float& u, glm::vec3& base, float& yaw, int* hand, float* sw) const override;
    bool story_player_press(glm::vec3& p, glm::vec3& n, float& u, float& secs) const override;
    int story_player_clip(float& time) const override;
    bool story_player_presses() const override;
    float story_player_next_place() const override;
    bool story_player_stands(glm::vec3& vel) const override;
    void story_weather();      // the scene's light and weather at its clock: the hour, rain, a strike of lightning (story_tick)
    bool story_draw_body(VkCommandBuffer cmd, const glm::mat4& vp) override;
    float story_lizard_surface(float x, float z) const;      // the ground as drawn, or the stone's own top (its mesh)
    const MpAvatar* story_body() const override;
    glm::vec3 story_eye() const override;
    void story_arrival_reset() override;
    float story_duck() const override;
    float story_sun_disc() const override;
    void story_lights_add() override;

    StoryState* story_ = nullptr;      // (story_state.h; made when the first scene plays)
};
} // namespace vibe
