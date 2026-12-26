#pragma once
// The military cargo ship of Port Shoreside (vehicles/cargo_ship.cpp; the rules: engine/cargo_ship.h).
#include "engine/cargo_ship.h"
#include "engine/cargo_ship_wake.h"
#include "engine/mesh_lod.h"
#include "engine/physics_world.h"
#include "engine/vk_engine.h"
#include <future>
#include <vector>

namespace vibe {

struct VulkanEngine::CargoShipState {
    struct Part {
        CastleMeshGpu g;
        glm::vec3 lmin{ 0.0f }, lmax{ 0.0f };
        enum Rig : uint8_t { Hull, Ramp, Scan1, Scan2 } rig = Hull;
        bool drawn = false, lantern = false;      // (lantern: burns at night only)
        glm::vec3 glow{ 0.0f };
    };
    cargo_ship::Body body;
    struct Read { std::vector<game::MeshGroup> groups; std::vector<MeshLods> lods; };
    struct Bank {                            // (cargo_ship.h kBank: the ship from far, the fine things close by; each comes and goes by itself)
        std::vector<Part> parts;             // (their geometry is owned here)
        std::future<Read> loading;
        Read got;                            // (read; made into parts a few a frame)
        size_t next = 0;
        bool made = false, missing = false;
    } banks[2];
    bool read = false, set = false, near_by = false;
    float clock = 0.0f, seen = -1.0f;        // her own clock in fixed steps, held to the harbour's; that clock when last looked at
    glm::mat4 now{ 1.0f }, prev{ 1.0f }, drawn{ 1.0f };
    // The player's step beside or on her while she lies across the world's axes (engine/cargo_ship.h Turned): false when it is not needed.
    bool walk(game::Player& player, const game::PlayerInput& in, const std::vector<collision::AABB>& others, float dt) const;
    float ramp = 1.5707963f, ramp_prev = 1.5707963f;
    cargo_ship::Pose pose{};                 // where and how fast (engine/cargo_ship.h)
    glm::vec2 ahead() const { return { std::cos(pose.heading), std::sin(pose.heading) }; }
    cargo_ship::wake::Wake wake;             // what she leaves on the sea, this frame (shaders/ship_wake.glsl)
    bool riding = false;
    uint32_t id = 0;                         // the body shots, crates and boats meet
    PhysicsWorld::BodyHandle handle = 0;
    float wash = 0.0f, bow = 0.0f, thrust[2] = {}, ring = 0.0f, smoke = 0.0f;
};

} // namespace vibe
