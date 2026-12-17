#pragma once

#include "engine/vk_engine/state/people.h"
#include "engine/world_sound.h"
#include "npc/npc.h"
#include "npc/car_kinds.h"

namespace vibe {

// Use the same appearance key as the rendered body, including a driver
// generated from the car's identity. Called only on a reaction event.
inline bool npc_reaction(WorldSound* sound, const npc::View& v, reactions::Cue cue, glm::vec3 mouth) {
    if (!sound) return false;
    const bool driver = v.kind == npc::Kind::Car;
    const uint32_t id = uint32_t(v.id) + (driver ? 1000u : 0u);
    const auto look = driver ? npc::driver_look(v.look,v.style) : v.look;
    const auto dress = driver ? ((v.style & npc::kCarPolice) ? npc::Dress::Garrison : npc::Dress::Civilian)
                              : npc::dress_of(v.look);
    const uint32_t person = ((id << 8) | uint32_t(look)) + 1u;
    return sound->react(person,people_look(person,uint8_t(dress)).female,cue,mouth);
}

} // namespace vibe
