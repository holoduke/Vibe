#pragma once
// story/story.cpp, story/lizard_skin.cpp: a system of the engine (engine/systems.h). New functions and variables of it go here.
#include "engine/vk_engine.h"

namespace vibe {

using StorySys = VulkanEngine::Sys<struct StorySysTag>;

template<> struct VulkanEngine::Sys<StorySysTag> : SysBase {
    using SysBase::SysBase;

    bool      story_start(const std::string& name);      // plays levels/city/story/<name>.seq (false: not there, or the player is busy)
    const char* story_refusal() const;      // why a scene may not start now (the menu's toast; game/story_seq.h refusal), nullptr = it may
    void      story_stop(bool skipped);      // ends it and gives the player back what he had
    bool      story_active() const;
    void      story_input(InputFrame& in, float dt);      // its keys (skip); the game's are blanked while it runs
    void      story_tick(float dt);      // the clock, the actors, the cues, the camera
    void      story_actors(float dt);
    void      story_env();      // (game_loop.cpp, after apply_environment) the scene's sun, clouds, haze
    bool      story_view(glm::vec3& eye, glm::mat4& view, float& fov) const;      // (world_render.cpp) the scene's camera
    bool      story_cut_now() const;      // this frame is the first of a film scene's new shot (veg_stream.cpp)
    float     story_dof(float& focus, float& aperture, float& radius, float out_height) const;      // (post_fx.cpp) the lens's depth of field
    float     story_blur_reach() const;      // (post_fx.cpp) how much longer the motion blur may reach
    void      story_hud();      // the letterbox, the fades, the title cards
    void      story_bus_views(std::vector<npc::View>& views) const;      // (jeep.cpp) a bus on rails, drawn as the shuttle bus
    void      story_obstacles(std::vector<npc::Obstacle>& obs) const;      // (jeep.cpp) ... and the traffic keeps clear of it
    void      story_parts(std::vector<const CastleMeshGpu*>& out) const;      // (castle_mesh.cpp) the props: the lizard, its stone
    void      story_props_setup();
    void      story_props_place();
    void      story_lizard_skin(std::vector<CastleMeshGpu>* parts, const game::story::LizardPose& pose);      // (story/lizard_skin.cpp)
    float     story_ground(float x, float z) const;
    glm::vec3 story_place(const game::story::Place& p) const;
    void      story_people_views(std::vector<npc::View>& views) const;      // (npc_world.cpp) the seated passengers, after the NPC world's views
    bool      story_player_seat(PlayerSeat& out) const;      // (player_body.cpp) the player's own body seated in the scene (Ritler)
    void      story_body_after_pose(float yaw);      // (player_body.cpp) ... posed: drawn as a body seen from outside
    bool      story_player_outfit(std::string_view& name) const;      // the player actor's `outfit <name>` while a scene plays (false: none)
    bool      story_player_look(float& yaw, float& pitch, float& w) const;      // the player actor's `gaze` now: degrees from his seat's way, its weight 0..1
    void      story_bag_place(float yaw);      // (story.cpp) ... the bag's frame, after his pose
    bool      story_player_carry(int& phase, float& u, glm::vec3& base, float& yaw, int* hand = nullptr, float* sw = nullptr) const;      // (player_body.cpp, agent "duffel") ... the duffel: game::story::Carry's phase and u, where it stands / goes (its bottom) and its yaw; the hand (1 right, 0 left) and switching (0 .. 1, < 0 none)
    bool      story_player_press(glm::vec3& p, glm::vec3& n, float& u, float& secs) const;      // ("press") ... pressing a tower button now: its face point, normal, the press's share and seconds
    int       story_player_clip(float& time) const;      // the clip that is his whole motion now (`act t take`, the walk with the bag), -1 none
    bool      story_player_presses() const;      // ("press") ... the scene has him press buttons (the story lift's doors are theirs)
    float     story_player_next_place() const;      // ("press2") ... seconds until the scene next places him (-1 none): a scene's lift ride's length
    bool      story_player_stands(glm::vec3& vel) const;      // (player_body.cpp) ... he is on his feet there (story_player_seat's place is where they are), walking at vel
    void      story_weather();      // the scene's light and weather at its clock: the hour, rain, a strike of lightning (story_tick)
    bool      story_draw_body(VkCommandBuffer cmd, const glm::mat4& vp);      // (world_render.cpp) ... and drawn
    float     story_lizard_surface(float x, float z) const;      // the ground as drawn, or the stone's own top (its mesh)
};

} // namespace vibe
