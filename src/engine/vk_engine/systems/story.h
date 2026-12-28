#pragma once
// What the engine asks of a level's own code here, and what it gets without one: the city's is levels/city/code/story_city.h
// (how it gets here: engine/level_code.h). What only that code needs goes there, not in this file.
#include "engine/vk_engine.h"

namespace vibe {

using StorySys = VulkanEngine::Sys<struct StorySysTag>;

template<> struct VulkanEngine::Sys<StorySysTag> : SysBase {
    using SysBase::SysBase;

    virtual bool story_start(const std::string&) { return false; }      // plays levels/city/story/<name>.seq (false: not there, or the player is busy)
    virtual const char* story_refusal() const { return "THERE IS NO STORY HERE"; }      // why a scene may not start now (the menu's toast; game/story_seq.h refusal), nullptr = it may
    virtual void story_stop(bool) {}      // ends it and gives the player back what he had
    virtual bool story_active() const { return false; }
    virtual void story_input(InputFrame&, float) {}      // its keys (skip); the game's are blanked while it runs
    virtual void story_tick(float) {}      // the clock, the actors, the cues, the camera
    virtual void story_env() {}      // (game_loop.cpp, after apply_environment) the scene's sun, clouds, haze
    virtual bool story_view(glm::vec3&, glm::mat4&, float&) const { return false; }      // (world_render.cpp) the scene's camera
    virtual bool story_cut_now() const { return false; }      // this frame is the first of a film scene's new shot (veg_stream.cpp)
    virtual float story_dof(float&, float&, float&, float) const { return 0.0f; }      // (post_fx.cpp) the lens's depth of field
    virtual float story_blur_reach() const { return 0.0f; }      // (post_fx.cpp) how much longer the motion blur may reach
    virtual void story_hud() {}      // the letterbox, the fades, the title cards
    virtual void story_bus_views(std::vector<npc::View>&) const {}      // (jeep.cpp) a bus on rails, drawn as the shuttle bus
    virtual void story_obstacles(std::vector<npc::Obstacle>&) const {}      // (jeep.cpp) ... and the traffic keeps clear of it
    virtual void story_parts(std::vector<const CastleMeshGpu*>&) const {}      // (castle_mesh.cpp) the props: the lizard, its stone
    virtual void story_people_views(std::vector<npc::View>&) const {}      // (npc_world.cpp) the seated passengers, after the NPC world's views
    virtual bool story_player_seat(PlayerSeat&) const { return false; }      // (player_body.cpp) the player's own body seated in the scene (Ritler)
    virtual void story_body_after_pose(float) {}      // (player_body.cpp) ... posed: drawn as a body seen from outside
    virtual bool story_player_outfit(std::string_view&) const { return false; }      // the player actor's `outfit <name>` while a scene plays (false: none)
    virtual bool story_player_look(float&, float&, float&) const { return false; }      // the player actor's `gaze` now: degrees from his seat's way, its weight 0..1
    virtual bool story_player_carry(int&, float&, glm::vec3&, float&, int* /*hand*/ = nullptr, float* /*sw*/ = nullptr) const { return false; }      // (player_body.cpp, agent "duffel") ... the duffel: game::story::Carry's phase and u, where it stands / goes (its bottom) and its yaw; the hand (1 right, 0 left) and switching (0 .. 1, < 0 none)
    virtual bool story_player_press(glm::vec3&, glm::vec3&, float&, float&) const { return false; }      // ("press") ... pressing a tower button now: its face point, normal, the press's share and seconds
    virtual int story_player_clip(float&) const { return -1; }      // the clip that is his whole motion now (`act t take`, the walk with the bag), -1 none
    virtual bool story_player_presses() const { return false; }      // ("press") ... the scene has him press buttons (the story lift's doors are theirs)
    virtual float story_player_next_place() const { return -1.0f; }      // ("press2") ... seconds until the scene next places him (-1 none): a scene's lift ride's length
    virtual bool story_player_stands(glm::vec3&) const { return false; }      // (player_body.cpp) ... he is on his feet there (story_player_seat's place is where they are), walking at vel
    virtual bool story_draw_body(VkCommandBuffer, const glm::mat4&) { return false; }      // (world_render.cpp) ... and drawn
    virtual const MpAvatar* story_body() const { return nullptr; }      // (tex_stream_gpu.cpp) the player's body as the scene draws it
    virtual glm::vec3 story_eye() const { return glm::vec3(0.0f); }      // (veg_stream.cpp) where the scene's camera stands
    virtual void      story_arrival_reset() {}      // (ui_pause.cpp: free roam begins) the hotel's welcome is still to come
    virtual float     story_duck() const { return 1.0f; }      // (pilot.cpp) the whole mix x this: a scene's `duck`, under its voice-over
    virtual float     story_sun_disc() const { return 0.0f; }      // (lens_fx.cpp) how much of the sun's disc a scene keeps through the haze
    virtual void      story_lights_add() {}      // (lights.cpp) the scene's own lights, into this frame's list
};

} // namespace vibe
