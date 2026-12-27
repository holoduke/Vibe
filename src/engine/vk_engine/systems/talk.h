#pragma once
// people/talk.cpp: a system of the engine (engine/systems.h). New functions and variables of it go here.
#include "engine/vk_engine.h"

namespace vibe {

using TalkSys = VulkanEngine::Sys<struct TalkSysTag>;

template<> struct VulkanEngine::Sys<TalkSysTag> : SysBase {
    using SysBase::SysBase;

    bool      talk_use();      // E: talk to the person looked at
    bool      talk_offered() const;      // the [E] TALK prompt shows now (player/seat.cpp: a talk takes the key before a seat)
    void      talk_input(InputFrame& in, float dt);      // the talk's keys; the game's are blanked while it runs
    void      talk_tick(float dt);      // the dialogue, the camera's shots, what the person does
    bool      talk_player_speaking(float* energy = nullptr) const;      // (people/talk.cpp) the player is saying his line in a talk; energy 0 .. 1: his stress now (the eased jaw opening of his line's face curve)
    bool      talk_active() const;      // a talk (or its camera's way back) is on
    bool      talk_view(glm::vec3& eye, glm::mat4& view, float& fov);      // (world_render.cpp) the film camera
    void      talk_hud();      // the prompt, the letterbox, subtitles and choices
    const struct TalkPerson* talk_person(uint16_t view_id) const;      // (npc_world.cpp) how the person talked to is posed
    float     talk_dof(float& focus) const;      // (post_fx.cpp) depth of field (0 none) and where it is sharp
    bool      talk_glass(glm::mat4& at, int& kind) const;      // (npc_world.cpp) the drink served on the counter
};

} // namespace vibe
