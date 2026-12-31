#pragma once
// What the engine asks of a level's own code here, and what it gets without one: the city's is levels/city/code/party_city.h
// (how it gets here: engine/level_code.h). What only that code needs goes there, not in this file.
#include "engine/vk_engine.h"
#include "engine/party_dj.h"
#include "engine/vk_engine/state/party.h"

#include <functional>

namespace vibe::bowler_grip { struct Grip; }      // people/bowler_grip.h
namespace vibe {

using PartySys = VulkanEngine::Sys<struct PartySysTag>;

template<> struct VulkanEngine::Sys<PartySysTag> : SysBase {
    using SysBase::SysBase;

    // THE PARTY CENTRE (levels/city/code/party_centre.cpp)
    virtual void party_tick(float) {}
    virtual void party_people_views(std::vector<npc::View>&, float) {}
    virtual void party_parts(std::vector<const CastleMeshGpu*>&) const {}
    virtual void party_destroy() {}
    virtual bool party_use() { return false; }
    virtual void party_hud() {}
    virtual double party_beats() const { return {}; }                                    // the club's beat now (partyplay::clip)
    virtual party::dj::Now party_dj_now() const { return {}; }                           // where the DJ's hands and eyes are now: npc_world.cpp
    virtual bool party_dancing() const { return false; }                                    // the player dances (E on the club's floor): player_body.cpp, tps.cpp
    virtual PlayerDance party_player_dance() const { return {}; }
    virtual PlayerBowl party_player_bowl() const { return {}; }                          // player_body.cpp, tps.cpp
    virtual void party_steer(game::PlayerInput&, float) {}                               // a tick of his feet while he bowls: to the mark behind the line, and the run-up itself (core/game_loop.cpp)
    virtual void party_bowler_size(int, glm::vec3, const bowler_grip::Grip&) {}                                // how tall and broad view `id` is drawn: the ball goes with that hand (npc_world.cpp)
    virtual uint8_t party_dance_net() const { return 0; }                               // the same for the network (PlayerState::dance: 0 none, 1 + which) ...
    virtual PlayerDance party_dance_of(uint8_t, uint32_t) const { return {}; } // ... and what another player who sent that does, on the beat heard here: net/multiplayer.cpp
    virtual bool party_dressed(int) const { return false; }                              // is view `id` one of its guests who dressed up (club, restaurant, the queue): npc_world.cpp, wear.txt "club"
    virtual bool party_indoors() const { return false; }                                    // the eye is inside the building, on any floor: sound_env.cpp
    virtual bool party_sealed() const { return false; }                                     // the eye is in the cellar where no window, door or stair shows the outside: what grows, the ground, the sea and the clouds are not drawn (nature/vegetation.cpp, nature/plant_gpu.cpp, terrain/terrain_patches.cpp, water/water_grid.cpp, render/atmosphere.cpp)
    virtual bool party_crowd() const { return false; }                                      // the eye is among a crowd there: npc_world.cpp shows more bodies
    virtual void party_at_doors(const std::function<void(glm::vec3 pos, glm::vec3 velocity)>&) const {}      // who of its people is walking near a street door: places/doors.cpp opens it for them
    virtual void party_frighten(glm::vec3) {}                       // a shot: whoever of its people is near makes for the doors
    virtual void party_lights_add_all(glm::vec3, float) const {}   // render/lights.cpp, each frame
    virtual void party_centre_fx(glm::vec3, const std::function<void(glm::vec3, glm::vec3, float, float, float, float, glm::vec3)>&, const std::function<void(glm::vec3, float, glm::vec3)>&) const {}      // fx.cpp: as beach_party_fx
    virtual float party_cellar_lamps(const glm::vec3&) const { return 1.0f; }     // (castle_mesh.cpp) 1 anywhere but in the club's hall, where the bar's shelves, the neon and the globes go down with the show
};

} // namespace vibe
