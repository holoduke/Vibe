#pragma once
// The speedboats at Port Shoreside (vehicles/speedboat.cpp; the physics: engine/speedboat.h).
#include "engine/mesh_lod.h"
#include "engine/vk_engine.h"
#include "engine/speedboat.h"
#include "engine/audio.h"
#include <future>
#include <vector>

namespace vibe {

struct VulkanEngine::SpeedboatState {
    struct Part {
        CastleMeshGpu g;
        glm::vec3 lmin{ 0.0f }, lmax{ 0.0f };
        enum Rig : uint8_t { Hull, Motor, Prop, Wheel, Lever, Fender } rig = Hull;
        uint8_t side = 0;
        bool drawn = false;
    };
    struct One {
        speedboat::Boat b;
        std::vector<Part> parts;             // (copies of the model's records with this boat's colours: the geometry is shared)
        glm::mat4 drawn{ 1.0f }, drawn_prev{ 1.0f };
        float     helm = 0.0f;               // the steering wheel's turn as drawn (rad)
        float     shaft = 0.0f;              // signed output shaft phase, mirrored on starboard
        // the network: who has it (0 nobody) and what their machine last said
        uint32_t  owner = 0;
        bool      manned = false;            // somebody sits at its wheel
        double    heard = -1e9;
        float     left = 0.0f;               // s since anybody was within 700 m of it (after 900 it is back at its berth)
        float     send_t = 0.0f;
        glm::vec3 net_p{ 0.0f }, net_v{ 0.0f };
        glm::quat net_q{ 1.0f, 0.0f, 0.0f, 0.0f };
        // spray and wake
        float     acc_side = 0.0f, acc_tail[2]{}, acc_air[2]{}, acc_mist = 0.0f, ring = 0.0f;
        // its sound
        uint32_t  snd_idle = 0, snd_run = 0, snd_wash = 0;
        float     snd_vol = 0.0f, started = 0.0f, slap_t = 0.0f;
        bool      running = false;
    } boats[speedboat::kCount];
    std::vector<CastleMeshGpu> model;        // owns the geometry
    std::future<std::vector<game::MeshGroup>> loading;
    std::vector<game::MeshGroup> groups;     // (read; made into parts a few a frame: boat_load)
    std::vector<vibe::MeshLods> lods;        // (theirs, worked out by the reader)
    size_t next = 0;
    bool  asked = false, made = false, clips = false;
    int   at = -1;                           // the boat this player drives (-1: none)
    int   cam = 0;                           // 0 behind it, 1 at the wheel
    bool  prev_cam = false, prev_mid = false, view_set = false;
    float look_yaw = 0.0f, look_pitch = 0.0f, look_idle = 0.0f;
    float chase_yaw = 0.0f, fov = 0.0f;
    glm::vec3 eye{ 0.0f };
};

} // namespace vibe
