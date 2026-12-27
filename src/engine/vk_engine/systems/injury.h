#pragma once
// people/gore.cpp, people/npc_hits.cpp, people/ragdoll.cpp, people/medic_world.cpp: a system of the engine (engine/systems.h). New functions and variables of it go here.
#include "engine/vk_engine.h"

namespace vibe {

using InjurySys = VulkanEngine::Sys<struct InjurySysTag>;

template<> struct VulkanEngine::Sys<InjurySysTag> : SysBase {
    using SysBase::SysBase;

    bool medic_hospital_line(const char* line, glm::vec3 base);      // a line of hospital.col that is one of the medics' ways (rocket.cpp)
    void medic_tick(float dt, float fast);      // (npc_tick) the service: made, stepped, sent; the bodies it took removed
    void medic_views(std::vector<npc::View>& views);      // (npc_tick) its ambulances and paramedics after the NPC world's views
    void medic_place_stretchers();      // (npc_tick) the stretchers' drawn parts
    void medic_obstacles(std::vector<npc::Obstacle>& obs) const;      // (jeep.cpp npc_feed_obstacles) the traffic keeps clear of them
    // What struck, when it was not a shot (car_hits.cpp; npc/hit_physics.h): kind 1 a car, 2 a blast; `vel` what it gives
    // the body's middle; `edge` the car's front edge above the road; `fate` 0 dead, 1 hurt, -1 by where a shot struck;
    // `walk` the speed it had on its feet (a shot body's limit along the ground).
    void finish_fall(Corpse& c);
    bool corpse_get_up(Corpse& c, float dt);
    void cancel_aid(Corpse& c);
    void corpse_spawn(const glm::mat4& model, const glm::mat4& view_inv, glm::vec3 velocity,
                      glm::vec3 hit_pos, glm::vec3 hit_dir, float power, const glm::vec3* part_velocity = nullptr,
                      const MpAvatar* from = nullptr, const CorpseBlow* blow = nullptr);      // from the pose in body_R_/body_P_; `from`: the body that was drawn (its look, its last frame)
    bool corpse_part_centres(const glm::mat4& model, glm::vec3* out) const;      // where the ragdoll's parts are in the pose in body_P_ (kCorpseParts of them)
    bool corpse_bolt_hits(glm::vec3 a, glm::vec3 b, glm::vec3& hit, bool heavy = false, bool close = false);      // a bolt through a body that fell: a knock, blood
    void corpses_update(float dt);
    // LIMBS SHOT OFF (people/gore.cpp; game/gore.h)
    void gore_cut(Corpse& c, int part, glm::vec3 dir, bool thrown);      // (thrown: with the bullet's push, blood and bleeding; else as loaded)
    void gore_rows(Corpse& c, const std::vector<int>& part_of);      // the body without them, and each on its own, after body_push_pose
    void gore_push_asleep(Corpse& c);      // a body at rest: the same rows again
    void gore_tick(Corpse& c, float dt);
    void gore_cam(glm::vec3& eye_out, glm::mat4& view) const;      // (VIBE_GORE_CAM: captures)
    void gore_stumps(const MpAvatar& a, glm::vec4* wounds, int slots) const;      // the raw ends, in the last wound slots (people.glsl)
    void corpse_obstacles(float dt);      // (ragdoll.cpp) chairs and the cars without physics, for the bodies that fell
    void medic_corpse_fell(Corpse& c, glm::vec3 hit_pos, const MpAvatar* from);      // (corpse_spawn) a body fell: a case for the ambulances - dead, or only wounded (an NPC hit in a limb) - medic_world.cpp
    bool medic_keeps_corpse(const Corpse& c) const;      // (corpses_update) not cleared away while an ambulance comes for it
    void corpses_destroy();
    void draw_corpses(VkCommandBuffer cmd, const glm::mat4& vp);
    // Shooting the station's people (npc_world.cpp) and what it leaves (blood: fx.cpp draws it).
    bool      npc_bolt_hits(glm::vec3 a, glm::vec3 b, glm::vec3& hit, bool heavy = true, bool close = false);
    void      blood_wound(int corpse, int part, glm::vec3 local, float flow = 1.0f, glm::vec3 out = glm::vec3(0.0f));      // (ragdoll.cpp corpse_spawn: where the shot struck the body)
    void      spawn_blood(glm::vec3 pos, glm::vec3 dir, bool fatal = false, bodyhit::Site site = {}, bool burst = false);      // (fatal: a pool spreads where the body lies)
    void      blood_update(float dt);
    // Whom a shot along a -> a + dir * len meets first, nothing solid before him: `at` a point on his body (npc_hits.cpp)
    bool      person_aim(glm::vec3 a, glm::vec3 dir, float len, float pad, glm::vec3& at);
    void      npc_test_input(InputFrame& in);      // (npc_world.cpp) VIBE_TEST_NPC_SHOOT: aims at somebody and pulls the trigger
    void      npc_hit(int agent, glm::vec3 hit, glm::vec3 dir, bool gradual = false, bodyhit::Site site = {}, bool cabin_fire = false);
    void      body_hit_sound(glm::vec3 at, bodyhit::Site site, bool plated);
    void      npc_event(const net::Event& e);      // (npc_world.cpp) from the network
};

} // namespace vibe
