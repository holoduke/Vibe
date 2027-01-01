#pragma once
// people/arrest_world.cpp: a system of the engine (engine/systems.h). New functions and variables of it go here.
#include "engine/vk_engine.h"
#include "game/arrest_scene.h"

#include <vector>

namespace vibe {

namespace npc { struct View; }

using ArrestSys = VulkanEngine::Sys<struct ArrestSysTag>;

// THE ARREST AS IT IS SEEN (game/arrest_scene.h: the order and the places): hands up, turned away, the officer up behind him, the cuffs.
template<> struct VulkanEngine::Sys<ArrestSysTag> : SysBase {
    using SysBase::SysBase;

    struct Held {
        uint32_t who = 0; bool mine = false;
        int officer = -1, unit = -1;      // (view numbers: who puts the cuffs on, and his car)
        glm::vec3 feet{0.0f};
        float yaw0 = 0.0f, yaw1 = 0.0f;   // the way he stood, and with his back to the officer
        game::arrest::Scene sc;
    };
    std::vector<Held> held;               // (the host: every arrested player; a client: its own)

    bool begin(uint32_t who, bool mine, glm::vec3 feet, float yaw);      // false: no officer near enough to make one of it
    bool tick(float dt);                  // true once: this machine's player is cuffed (or nobody could come)
    void end(uint32_t who);               // he is taken away
    const Held* mine() const { for (const Held& h : held) if (h.mine) return &h; return nullptr; }
    // Who of the police has to do with one of them, for people/wanted_world.cpp: the officer who makes the arrest, or one who covers him.
    const Held* of_unit(int unit, uint32_t was_after) const;      // (a unit that is kept: his, or one that was after the same man)
    const Held* of_officer(int view, glm::vec3 pos, int unit, bool& contact) const;
    // The poses: this machine's player's hands; the officer's (`model`: his body's place in the world).
    void player_pose(anim::CharacterAnimationInput& in, const glm::mat4& model);
    bool body_yaw(float& yaw) const;
    void officer_pose(const npc::View& v, const glm::mat4& model, anim::CharacterAnimationInput& in) const;
    // The cuffs, as they lie round the drawn wrists. How many.
    int  cuffs(glm::mat4 out[2]) const;
    bool view(glm::vec3& eye, glm::mat4& view, float& fov);

    int   cam_ = -1;           // which of arrest_scene.h camera(); -1: the game's own
    bool  cut_ = false;        // seen from his own eyes until now: the picture cuts to it (from behind him it glides there)
    bool  clicked_[2]{};
    glm::mat4 body_{1.0f}; float tall_ = 1.0f;      // (this machine's player as drawn last, and his shoulders' height against arrest_scene.h's)
};

} // namespace vibe
