#pragma once
// The physics world's plain structs that other headers name in their own declarations (engine/physics_world.h has
// them as PhysicsWorld::StaticBox, ::OrientedBox, ::CorpseCar, ::VehicleState - the same types). They are here so that
// vk_engine.h can declare functions that take them WITHOUT including physics_world.h: that header changes often and
// reached 165 files through vk_engine.h; a file that calls the physics includes physics_world.h itself
// (docs/ARCHITECTURE.md "Build speed, fourth round"). Add a struct here only when such a declaration needs it.
#include <cstddef>
#include <cstdint>

#include <glm/mat4x4.hpp>
#include <glm/vec3.hpp>
#include <glm/vec4.hpp>

namespace vibe {

// Axis-aligned bounds. Only streamed static cells use the rock profiles.
struct PhysStaticBox {
    glm::vec3 center, half_extents;
    enum class Profile : uint8_t { Box, RockCap, RockFlank };
    Profile profile=Profile::Box;
};
// ... and one turned about the vertical (guard rails, poles: vehicle obstacles).
enum class ObstacleMaterial : uint8_t { Concrete, Steel, Timber };
struct PhysOrientedBox {
    glm::vec3 center, half_extents;
    float yaw;
    ObstacleMaterial material = ObstacleMaterial::Concrete;
};
// A car without physics of its own, for a fallen body to land on (corpse_cars_set).
struct PhysCorpseCar { uint32_t key = 0; glm::mat4 body{1.0f}; const PhysStaticBox* boxes = nullptr; size_t n_boxes = 0; };
// The driven vehicle as the physics has it this step.
struct PhysVehicleState {
    glm::mat4 body{1.0f};
    glm::mat4 wheel[4];                // world; the wheel mesh's axle is +x
    bool      wheel_contact[4]{};
    // Zero for rigid or network poses which do not include tyre deflection.
    float     rolling_scale[4]{};
    float     wheel_spin[4]{}, wheel_slip[4]{}, suspension[4]{};
    glm::vec3 velocity{0.0f}, angular_velocity{0.0f};
    float     steer = 0.0f, rpm = 0.0f;
    float     clutch = -1.0f;    // 0 open .. 1 engaged, negative without a drivetrain sample
    float     shaft_load = 0.0f; // crank torque transmitted / peak torque, negative on engine braking
    int       gear = 0;
    bool      shifting = false;          // a change of gear under way (the cage car; engine/traction.h)
    bool      active = false;
    glm::vec4 flex{0.0f};              // the cage-driven car: the chassis' live twist and bend (cage_car.h Car::flex)
};

}  // namespace vibe
