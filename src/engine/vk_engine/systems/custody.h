#pragma once
// people/custody_world.cpp, people/wanted_world.cpp, people/security_world.cpp: a system of the engine (engine/systems.h). New functions and variables of it go here.
#include "engine/vk_engine.h"

namespace vibe {
namespace npc { class SecurityCentre; }
namespace game { struct VaultPlan; }

using CustodySys = VulkanEngine::Sys<struct CustodySysTag>;

template<> struct VulkanEngine::Sys<CustodySysTag> : SysBase {
    using SysBase::SysBase;

    bool weapon_pickup_use();
    game::WeaponPickup weapon_pickup_focus() const;
    bool station_weapon_origin(glm::vec3& origin) const;
    // Craters that last, holes in the road, the security centre (security_world.cpp; its state is that file's),
    // and the earth a bomb throws up (blast_dirt.cpp).
    void crater_note(glm::vec3 pos, float rc, float depth, bool stored);      // (make_crater) a new crater: the list, the hazard, the incident
    void craters_frame();      // (tick_fx) the scene UBO's slots - the nearest to the eye - and the hazards
    void hazard_obstacles(std::vector<npc::Obstacle>& obs) const;      // (jeep.cpp npc_feed_obstacles) the holes near a road
    bool low_barrier(glm::vec3 feet, glm::vec2 way, float v, game::VaultPlan& plan) const;      // a rail, a low wall, a fence before somebody: the plan over it (npc.h set_barrier)
    bool offroad_solid(glm::vec3 p, float r) const;      // what stands off the road there (going round a hole)
    void security_report(int kind, glm::vec3 pos, float severity, float radius = 0.0f);      // THE ONE WAY IN for an incident (npc/security.h IncidentKind)
    void security_tick(float dt);      // (tick_fx) dispatch, the flares
    void security_posts(npc::World& w);      // (npc_world.cpp, before populate) where police and soldiers stand by: levels/city/world/home.posts
    npc::SecurityCentre& centre();           // the one centre: its radio() is what a receiver would hear (npc/radio.h)
    // WANTED (people/wanted_world.cpp, game/wanted.h, npc/armed.h; its state is that file's): the players' stars, the
    // police that hunt them, the armed people's fire. The host's (or a game alone) decides; a client is told.
    void wanted_crime(uint32_t who, int crime, glm::vec3 at, int victim = -1);      // a crime by that player (game::wanted::Crime); who: net id, 0 alone
    bool wanted_seen(glm::vec3 at, uint32_t who, int victim);      // does anybody but the victim see it, there or at that player?
    bool wanted_standing(int view) const;      // that person is there, not shot down
    void wanted_shot(uint32_t who, glm::vec3 origin, glm::vec3 dir);      // a shot of that player's: near people, near armed people
    void wanted_clear(uint32_t who);      // clear stars on death or a manual restart
    void wanted_died(uint32_t who);
    void wanted_tick(float dt);      // (tick_fx) seen, decay, the hunt, arrests, the armed people's fire
    void wanted_event(const net::Event& e);      // (multiplayer.cpp) Event NpcFire / Wanted from the host
    void wanted_player_hit(float dmg, glm::vec3 from, glm::vec3 dir);      // this machine's player hit by an NPC's shot
    // BUSTED (people/custody_world.cpp, game/custody.h; its state is that file's): an arrest - the caption, a fade, and the player
    // stands outside the police station, his weapons and some of his money gone; the host decides, each machine runs its own player's.
    void custody_arrest(uint32_t who, int stars, glm::vec3 at);      // (the authority's: wanted_world.cpp's arrest) the verdict, told to his machine
    void custody_begin_local(const game::custody::Verdict& v);      // this machine's player: the sequence begins
    void custody_input(InputFrame& in, float dt);      // (vk_engine.cpp) held: the keys taken, the hands empty
    void custody_event(const net::Event& e);      // (multiplayer.cpp) Event::Custody
    void custody_tick(float dt);      // (tick_fx) the sequence, the hooks
    void custody_tour(float dt);      // (VIBE_STATION_TOUR: the pictures)
    bool sight_clear(glm::vec3 a, glm::vec3 b, float margin = 0.8f) const;      // a line of sight: the static world, through see-through things (npc/armed.h line_seen)
    bool car_hides(glm::vec3 from, glm::vec3 p) const;      // a car near `p` stands between it and `from`
    int  shown(glm::vec3 from, glm::vec3 head, glm::vec3 chest, bool in_car) const;      // npc/armed.h "what of him shows"
    void      crater_filled(glm::vec3 pos, float radius);      // (security_world.cpp) a hole made good: its record goes
    bool      works_fill_crater(uint32_t hole, glm::vec3 pos, float radius, float from, float to);      // (works_world.cpp -> craters) the hole's ground raised from one fill to another
};

bool custody_active();      // this machine's player is under arrest, at the desk or being let out (people/custody_world.cpp)

} // namespace vibe
