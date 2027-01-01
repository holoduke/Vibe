#pragma once
// npc_world.cpp: a system of the engine (engine/systems.h). New functions and variables of it go here.
#include "engine/vk_engine.h"

namespace vibe {

using NpcsSys = VulkanEngine::Sys<struct NpcsSysTag>;

template<> struct VulkanEngine::Sys<NpcsSysTag> : SysBase {
    using SysBase::SysBase;

    void npc_dying_pose(float dt);
    bool dying_bolt_hits(glm::vec3 a, glm::vec3 b, glm::vec3& hit, bool heavy, bool close);      // a bolt through somebody on his way down: the physics has him at once
    // AN NPC'S MUZZLE (2026-12-10, agent "cops"; for the firing code - wanted_world.cpp): the drawn gun's muzzle tip in world space
    // and its bore's direction, from the pose last made for that view index (npc_views_, the agent's index); false when that
    // person is not drawn or holds no gun (then: eye height + the aim). Host and clients alike (npc_world.cpp, engine/held_muzzle.h).
    bool npc_muzzle(uint32_t agent_index, glm::vec3& pos, glm::vec3& dir) const;
    void      npc_tick(float dt);
    void      shot_past(glm::vec3 origin, glm::vec3 dir);      // a round fired: the armed it passes close by duck
    void      npc_pose(float dt);
    void      draw_npc_bodies(VkCommandBuffer cmd, const glm::mat4& vp);
    void      npc_set_ground();      // (npc_world.cpp: the open land, for the hikers)
    void      npc_wire(npc::World& w);      // what a world of people asks the game: the land, floors, roofs, cover, who hears what (home's, and a hosted place's: places/sector_people.cpp)
    void      npc_crowd_show(float dt);      // (npc_world.cpp THE CROWD: screams, VIBE_LOG_CROWD, VIBE_CROWD_CAM, VIBE_TEST_CROWD_KILL)
};

} // namespace vibe
