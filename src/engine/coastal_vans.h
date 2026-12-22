#pragma once

#include <glm/vec3.hpp>
#include <array>
#include "engine/physics_world.h"

namespace vibe::coastal_vans {

// Player cars only. This western strip has no commuter bays (the nearest
// commuter row is x=16). Keep one clear bay between doors. Local +z is south.
struct Van {
    const char* dir;
    glm::vec3 paint;
    float north;
    bool trail;
};
inline const std::array<Van,2> cars{{
    {"assets/bries", {.012f,.167f,.165f},  7.25f, false},
    {"assets/storm", {.735f,.099f,.014f}, 12.25f, true}
}};

inline glm::vec3 parking(glm::vec3 tower, const Van& van) {
    // x, z, vehicle yaw. Face the western aisle, clear of the centre crossing.
    return {tower.x + 10.1f, tower.z - van.north, 1.57079633f};
}

inline void tune(PhysicsWorld::VehicleDesc& t, bool trail) {
    t.electric = true;
    t.mass = trail ? 2550.f : 2170.f;
    t.com_height = trail ? .66f : .54f;
    t.front_weight = trail ? .51f : .49f;
    t.front_drive = trail ? .48f : .32f;
    // One fixed reduction. The standard reverse ratio has the same magnitude.
    t.gears = {3.4f};
    t.final_drive = trail ? 3.32f : 2.85f;
    t.engine_torque = trail ? 635.f : 488.f;
    t.engine_max_rpm = trail ? 11500.f : 12200.f;
    t.engine_idle_rpm = 0.f;
    t.engine_inertia = .19f;
    t.shift_time = .09f;
    t.engine_loudness = trail ? .88f : .78f;
    t.suspension_rest = trail ? .32f : .22f;
    t.suspension_travel_up = trail ? .22f : .12f;
    t.suspension_travel_down = trail ? .14f : .11f;
    t.suspension_hz = trail ? 1.47f : 1.78f;
    t.suspension_damping = .56f;
    t.antiroll = trail ? 5300.f : 6700.f;
    t.max_steer = .57f;
    t.brake_torque = trail ? 5100.f : 4300.f;
    t.handbrake_torque = 6100.f;
    t.grip = trail ? 1.02f : 1.095f;
    t.wheel_mass = trail ? 36.f : 25.f;
    t.drag = trail ? .82f : .68f;
}
} // namespace vibe::coastal_vans
