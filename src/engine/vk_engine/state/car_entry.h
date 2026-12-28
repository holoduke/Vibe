#pragma once
// Getting into and out of a car, the engine's side (vk_engine/car_entry.cpp; the sequence: engine/car_entry.h).
// The local player's run and the runs other players are seen doing. vk_engine.h holds a pointer
// (private_state.cpp makes and frees it).
#include "engine/vk_engine.h"
#include "engine/car_entry.h"

#include <cstdint>
#include <unordered_map>

namespace vibe {

struct VulkanEngine::CarEntryState {
    struct Run {
        bool       active = false;
        JeepState* car = nullptr;
        int        car_index = -1;
        car_entry::Plan plan;
        int guest=-1;
        car_entry::Plan passenger;
        car_entry::Frame passengerFrame;
        float      t = 0.0f;              // seconds into it
        float      rate = 1.0f;           // 1; quicker when the key is pressed again or a shot strikes
        glm::vec3  last_feet{0.0f};       // (the feet's speed)
        bool       has_last = false;
        glm::mat4  last_model{1.0f};      // the frame he was posed in last, and whether that was the seat's: a change of it is told to the animator
        int        framed = 0;            // 0 nothing yet, 1 on his feet's, 2 on the seat's
        car_entry::Phase logged = car_entry::Phase::Done;
    };
    Run local;
    std::unordered_map<uint32_t, Run> remote;      // by player id
    // THE CITY'S PEOPLE (2026-12-28): who gets in or out of a car that is shown does it by the same plan (people_entry)
    struct Person {
        car_entry::Plan plan;
        car_entry::Frame f;
        JeepState* car = nullptr;
        bool      enter = true, seen = false;
        glm::vec3 at{0.0f};               // where he was drawn last; after he is out: how far that is from where he is said to be
        float     yaw = 0.0f;
    };
    std::unordered_map<uint32_t, Person> people;   // by view id
    // the camera: last frame's head (world), and the view as it eases
    glm::vec3 head{0.0f};
    bool      head_ok = false;
    glm::vec3 eye{0.0f}, start_eye{0.0f};
    float     yaw = 0.0f, pitch = 0.0f;
    uint32_t  hit_seen = 0;
};

}  // namespace vibe
