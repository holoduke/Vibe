#pragma once
// vehicles/car_crash.cpp, vehicles/car_colliders.cpp, car_crashfx.cpp, car_damage.cpp, car_hits.cpp, car_shot.cpp, car_smoke.cpp: a system of the engine (engine/systems.h). New functions and variables of it go here.
#include "engine/vk_engine.h"

namespace vibe {

using CarCrashSys = VulkanEngine::Sys<struct CarCrashSysTag>;
bool film_car_at(int car, float& x, float& z, float& yaw);      // VIBE_FILM_CARS: where a film wants that car of the players' (film_stunts.cpp)

template<> struct VulkanEngine::Sys<CarCrashSysTag> : SysBase {
    using SysBase::SysBase;

    // Car smoke (vk_engine/car_smoke.cpp; the rules: engine/car_smoke.h): exhaust puffs, tyre smoke, the boost's afterfire.
    void  car_smoke_tick(float dt);
    float car_tyre_smoke(JeepState& J, int w, glm::vec3 g, glm::vec3 axle, glm::vec3 up, glm::vec3 v, float dt, bool hard);
    float car_exhaust_shimmer(const JeepState* c) const;
    float car_boost_view() const;      // 0..1: how far the driven car's boost is in (the view's motion blur: post_fx.cpp)
    void      jeep_player_colliders(std::vector<collision::AABB>& out) const;      // the cars as obstacles for a player on foot (jeep.cpp)
    float     corpse_car_bodies(glm::vec3 at, float reach, std::vector<PhysCorpseCar>& out, bool exterior) const;      // returns fire inside the occupied cabin (jeep.cpp)
    // ---- Cars that strike people, blasts that throw them (car_hits.cpp; the maths: npc/hit_physics.h) ----
    void      car_hits_tick(float dt);      // (npc_tick, after the systems stepped) the NPC cars' strikes, the driven car against people
    bool      npc_struck(int agent, glm::vec3 car_vel, float closing, float car_mass, float edge, bool tell, uint32_t driver=1, uint32_t car=0);      // somebody of the NPC world struck by a car: down, hurt or dead
    void      npc_bumped(int agent, glm::vec3 dir);      // ... touched by one that creeps: a stagger
    void      npc_blast(glm::vec3 centre, float reach, float at_centre);      // a blast: whoever is within reach is thrown (the fallen too)
    void      npc_blasted(int agent, glm::vec3 vel);      // ... one of them (also told by the network)
    void      player_struck(glm::vec3 car_vel, float closing, float car_mass);      // this machine's player on foot struck by a car
    void      car_damage_tick(float dt);      // after the physics: blows and scrapes, fallen pieces, bent meshes, the network
    void      car_damage_destroy();
    glm::mat4 car_piece_m(const JeepState& J, int piece, const glm::mat4& attached, bool prev) const;      // a piece's place: attached, hanging loose, fallen
    glm::mat4 car_cap_m(const JeepState& J, int piece, const glm::mat4& body) const;      // the dark panel behind a piece: there once it came off
    float     car_steer_bias(const JeepState& J) const;      // a bent front pulls the steering a little
    float     car_engine_health(const JeepState& J) const;      // 0..1: a crushed front loses power, smokes, dies (car_damage.cpp)
    float     car_engine_power(const JeepState& J) const;      // what of the engine's power is left (0: dead)
    glm::mat4 car_window_m(const JeepState& J, int window, const glm::mat4& host) const;      // a window's glass: in place, wound down, or gone (broken; car_damage.cpp)
    glm::mat4 car_wheel_m(const JeepState& J, int wheel, const glm::mat4& attached) const;      // a wheel: on its car, or come off (on its own tumbling body)
    bool      car_glass_ray(glm::vec3 a, glm::vec3 b, glm::vec3 dir);      // a bolt's way against the cars' windows (combat.cpp)
    void      car_glass_blast(glm::vec3 pos, float radius);      // a blast bursts the cars' windows near it
    // The crumple field (car_damage.cpp, at its end; engine/car_deform.h): every car shown can be dented
    void      car_blast(glm::vec3 pos, float size);      // a blast dents the cars round it
    void      car_npc_impact(int agent, glm::vec3 p, glm::vec3 n_out, float closing, bool tell);      // a blow to a car of the NPC world (p, the way out of it: world); tell: the other machines too
    void      car_impact_event(const net::Event& e);      // ... as another machine tells it (Event::CarImpact)
    float     car_wheel_grip(const JeepState& J, int wheel) const;      // what a wheel knocked out of line keeps of its grip
    void      film_push(const JeepState& me);      // VIBE_FILM_PUSH: a film's race car, quicker than it is
    void      film_throw(JeepState& me);      // VIBE_FILM_THROW: a film's crashes, the driven car set on its way (film_stunts.cpp)
    void      car_deform_tests();      // VIBE_TEST_CAR_WALL / _NPC_HIT / _BLAST
    // LASER SHOTS AT CARS (car_shot.cpp, 2026-12-01): the first car on the segment a..b (every car shown: the
    // players', the NPC world's; its body as two boxes - below the windows and the cabin - and its wheels; a
    // ray through a window goes on), and what the shot does to it (car_damage::shot: scorch, tyre, engine, fire,
    // blowing up). car_shot_tick: the fires, the blasts, the flat tyres' sparks (car_damage_tick calls it).
    bool      car_shot_find(glm::vec3 a, glm::vec3 b, glm::vec3& hit, glm::vec3& n_out, JeepState*& car, size_t* panel = nullptr);
    JeepState* car_at(glm::vec3 p, float skin) const;      // the car whose body holds that place (its box and `skin` m round it): a round its collision hull stopped between two panels
    void      car_shot_apply(JeepState& car, glm::vec3 hit, glm::vec3 dir, bool ours,
                             size_t panel = SIZE_MAX, glm::vec3 normal = {}, float scale = 1.f);
    void      car_shot_tick(float dt);
    bool      car_tyre_flat(const JeepState& J, int wheel) const;
    void      car_cabin_hit(JeepState& J, glm::vec3 centre, glm::vec3 up, bool fire);
    void      car_explode_fx(JeepState& J);
    void      car_damage_reset(JeepState& J);      // as new (an NPC car's model lent to another car of the traffic)
    void      car_glass_burst(const JeepState& J, int window);      // a broken window's glass flies (glass.cpp's pieces)
    // CRASH SPECTACLE (vk_engine/car_crashfx.cpp, 2026-12-05; the rules: engine/car_crashfx.h): a torn-off wheel rolls
    // away on a rubber body, cracked panes, sparks off scraping steel, a wrecked engine's fire; Event::CarFx.
    void      car_crashfx_tick(float dt);      // (car_damage_tick, at its end)
    void      car_crashfx_wheel_spawn(JeepState& J, int wheel);      // (car_damage_tick) the wheel that came off, as a body of its own
    void      car_crashfx_lights(std::vector<glm::vec4>& out) const;      // (descriptors.cpp) the fires' and the scrapes' light: pairs (place + reach, colour x strength)
    void      car_crashfx_heat(std::vector<glm::vec4>& out, glm::vec3 eye) const;      // (lens_fx.cpp) the hot air over a burning car shimmers: pairs as airfield_heat_sources
    glm::vec3 cam_eye() const;      // where the camera is (the view's; a test drive may leave the player's body far behind)
    bool      car_glass_crack(const CastleMeshGpu* gp, glm::vec4& at, float& code) const;      // (fx.cpp) a car pane's web: where it was struck (world) + how far it has grown; glass.frag's code
    bool      car_fire_smoke(const JeepState& J, float& mass, float& soot, float& heat, float& rise, float& rate, float& bright, float& radius_k) const;      // (car_smoke.cpp) a burning engine's smoke
    void      car_crashfx_event(const net::Event& e);      // (multiplayer.cpp) Event::CarFx from the machine that speaks for the car
    float     jeep_draw_w(const CastleMeshGpu* g) const;      // tex_params.w of a car's part: -2 a damaged car's (scratches), else -1
    void      car_damage_restore(const JeepState& from, size_t first);      // a copy of a car's parts made at `first`: the kind's own meshes, not the bent ones
    uint64_t  car_damage_signature() const;
    void      car_damage_receive(const uint8_t* d, size_t n, uint16_t key);      // another machine's word on one of its cars (key: which, net_state.h car_key_*)
    void      car_mesh_write(std::vector<CastleMeshGpu>& parts, const std::vector<std::vector<Vertex>>& verts, const std::vector<const std::vector<uint32_t>*>& idx, bool create, VkCommandBuffer cb, std::vector<std::pair<VkBuffer, VmaAllocation>>& temp);
    void      cars_collide(float dt);      // the other cars as bodies for the simulated one; who strikes whom
    void      npc_feed_obstacles();      // the players' cars near the road, for the NPC engine's traffic
    void      npc_car_push(const net::Event& e);      // (the host's) a client's car struck an NPC car
    glm::vec4 jeep_flex() const;      // the driven cage car's live twist and bend, as shown (scene UBO car_flex)
};

} // namespace vibe
