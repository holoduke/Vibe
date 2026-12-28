#pragma once
// vehicles/car_seats.cpp, vehicles/car_taking.cpp, vehicles/car_view.cpp, car_entry.cpp, vehicles/police_cars.cpp: a system of the engine (engine/systems.h). New functions and variables of it go here.
#include "engine/vk_engine.h"

namespace vibe {

using CarSeatsSys = VulkanEngine::Sys<struct CarSeatsSysTag>;

template<> struct VulkanEngine::Sys<CarSeatsSysTag> : SysBase {
    using SysBase::SysBase;

    bool      jeep_driver(glm::mat4& hip, glm::vec3& hand_l, glm::vec3& hand_r, float& legs, anim::SeatExtras* more = nullptr) const;      // the driver's seat and the wheel's rim, world (player_body.cpp)
    void      jeep_place(JeepState& J, const PhysVehicleState& prev, float dt);
    bool      ar_vehicle_input(bool pressed, bool held, float dt);
    car_access::Target fleet_access(int slot) const;
    car_access::Target npc_access(int agent, const JeepState* shown = nullptr) const;
    void      ride_test_view();      // (jeep_ride_place) VIBE_TEST_RIDE_AIM / VIBE_TEST_RIDE_CAM
    glm::mat4 ride_hip(int car, float lean) const;
    bool      ride_seat_pose(int car, float lean, float yaw, float pitch, glm::mat4& hip, glm::vec3& hand_l, glm::vec3& hand_r, float& legs, anim::SeatExtras* more) const;
    void      ride_tick(InputFrame& in, float dt);      // (jeep_tick, a passenger) the lean, the arc
    void      ride_check_bump();      // (jeep_ride_place) the head out of the window strikes something
    // the lean's clip over the upper body (car_lean_out going out, car_lean_in coming back; `rising`: going out) - car_entry.cpp
    void      ride_lean_layer(int car, float lean, bool rising, anim::CharacterAnimationInput& in) const;
    car_access::Target nearby_car() const;
    car_access::Target parked_access(glm::vec3 at) const;      // a car in a place's bay (jeep.cpp)
    bool      take_parked(glm::vec3 at, uint32_t taker);
    bool      parked_make(net::NpcCarTaken t);
    bool      enter_target(const car_access::Target& target, bool hacked = false);
    bool      guest_take(int agent, bool hacked);      // (car_taking.cpp) a car of a hosted place's own traffic
    bool      npc_request_car(int agent, bool hacked);
    void      npc_remote_take(const net::Event& e);
    void      npc_car_test(InputFrame& in);      // (jeep.cpp) VIBE_TEST_NPC_CAR: into an NPC car, and away
    bool      npc_host_take(int agent, uint32_t taker, bool hacked);      // (jeep.cpp) the authority lets the car go and tells everybody
    bool      npc_car_make(const net::NpcCarTaken& t);      // (jeep.cpp) ... and every machine makes it one of the players' cars
    void      npc_taken_record(int agent, net::NpcCarTaken& t) const;      // (jeep.cpp) what a taken car's record says of it (kind, look, paint, where it stands)
    int       car_wire_kind(const JeepState& J) const;      // (jeep.cpp) what kind a players' car is (npc/car_kinds.h; -1 none)
    int       npc_service_of(int agent, int& k) const;      // (jeep.cpp) a view that is an ambulance (1) or a quarry lorry (2), its number k; 0 neither
    void      car_work_tick(JeepState& J, float dt, bool driven, bool key = false);      // (jeep.cpp) the vehicle function key (G, Action::Vehicle): an ambulance's siren, a tipper's body; its load
    void      npc_enter_test(InputFrame& in);      // (jeep.cpp) VIBE_TEST_ENTER=<kind>: to the nearest vehicle of that kind, in, and away
    void      npc_taken_tick(float dt);
    bool      car_entry_begin(JeepState& J, bool enter);
    bool      car_entry_busy() const;      // the local player is getting in or out
    void      car_entry_hurry();      // the key again: quicker
    void      car_entry_cancel();      // stopped where it is (killed)
    void      car_entry_tick(float dt);      // (jeep_after_sim) the runs on, the doors, the camera, the ends
    bool      car_entry_pose(uint32_t who, anim::CharacterAnimationInput& in, glm::mat4& model);      // 0: the local player; else a remote player id
    void      car_entry_after_pose(const anim::CharacterAnimator& a, const glm::mat4& model);      // the head, for the camera
    void      people_entry(std::vector<npc::View>& views, float dt);      // the city's people at a car's door: where they are and what they do, by the same plan (npc_tick)
    int       people_entering(uint32_t who) const;      // 1: getting into a car just now, 2: out of one, 0: neither
    int       people_entry_clip(uint32_t who, bool enter) const;      // the clip that car wants (-1: he is at none), and what his hands hold
    void      people_entry_hands(uint32_t who, anim::CharacterAnimationInput& in, const glm::mat4& model) const;
    void      car_entry_event(const net::Event& e);
    void      police_init();      // the light bars' meshes
    void      police_place(float dt);      // ... where they are and whether they flash; the traffic's log
    void      jeep_ride_place();
    bool      jeep_passenger_seat(int car, glm::mat4& hip, glm::vec3& hand_l, glm::vec3& hand_r, float& legs, anim::SeatExtras* more = nullptr) const;
    float     jeep_fov_extra() const;      // degrees the driven car's view widens with speed and boost (world_render.cpp)
    float     jeep_view_roll() const;      // the seat view's roll about the line of sight, radians (world_render.cpp)
    bool      jeep_cockpit() const;      // the eye is in the driver's seat (the seat view): the driver's head is not drawn
    bool      jeep_seat_of(uint32_t player, glm::mat4& hip, glm::vec3& hand_l, glm::vec3& hand_r, float& legs, anim::SeatExtras* more = nullptr) const;      // the seat of the car that player drives
    static void      jeep_seat(const JeepState& J, glm::mat4& hip, glm::vec3& hand_l, glm::vec3& hand_r, float& legs, anim::SeatExtras* more = nullptr);
    static void      jeep_seat_feet(const JeepState& J, bool passenger, anim::SeatExtras& e);      // where that car has its occupant's feet and back
    void      jeep_after_sim(float dt);
    void      jeep_hud();
    uint64_t  jeep_signature() const;
};

} // namespace vibe
