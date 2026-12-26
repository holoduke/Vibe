#pragma once
// What the rest of the engine asks the party centre (places/party_centre.cpp; engine/party_centre.h has the rules).
#include "engine/hotel_cast.h"
#include "engine/party_dj.h"

#include <functional>

namespace vibe {
double party_beats();                                    // the club's beat now (partyplay::clip)
party::dj::Now party_dj_now();                           // where the DJ's hands and eyes are now: npc_world.cpp
bool party_dancing();                                    // the player dances (E on the club's floor): player_body.cpp, tps.cpp
struct PlayerDance { const char* clip = nullptr; float share = 0.0f; };      // ... which clip, how far through its loop (0..1)
PlayerDance party_player_dance();
struct PlayerBowl { bool on = false, throws = false; float t = 0.0f; };      // the player bowls: t seconds from the moment the ball leaves the hand; throws: the throw's clip plays
PlayerBowl party_player_bowl();                          // player_body.cpp, tps.cpp
uint8_t party_dance_net();                               // the same for the network (PlayerState::dance: 0 none, 1 + which) ...
PlayerDance party_dance_of(uint8_t dance, uint32_t who); // ... and what another player who sent that does, on the beat heard here: net/multiplayer.cpp
bool party_dressed(int id);                              // is view `id` one of its guests who dressed up (club, restaurant, the queue): npc_world.cpp, wear.txt "club"
bool party_indoors();                                    // the eye is inside the building, on any floor: sound_env.cpp
bool party_sealed();                                     // the eye is in the cellar where no window, door or stair shows the outside: what grows, the ground, the sea and the clouds are not drawn (nature/vegetation.cpp, nature/plant_gpu.cpp, terrain/terrain_patches.cpp, water/water_grid.cpp, render/atmosphere.cpp)
bool party_crowd();                                      // the eye is among a crowd there: npc_world.cpp shows more bodies
void party_frighten(glm::vec3 at);                       // a shot: whoever of its people is near makes for the doors
void party_lights_add_all(glm::vec3 eye, float night);   // render/lights.cpp, each frame
void party_centre_fx(glm::vec3 eye, const std::function<void(glm::vec3, glm::vec3, float, float, float, float, glm::vec3)>& beam,
                     const std::function<void(glm::vec3, float, glm::vec3)>& blob);      // fx.cpp: as beach_party_fx
}  // namespace vibe
