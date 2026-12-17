#pragma once
#include "engine/cage_car.h"
#include "engine/car_response.h"

namespace vibe::car_response {

struct SteeringInput {
    float value;
    bool analog;
};

// Window already applied the player's dead zone and response curve
// to CarPad::steer. A consumed move axis stays consumed, even if the
// controller is still held. Retain the old arbitration with a held key.
inline SteeringInput driver_axis(float keys,float move,float mapped) {
    if (move==0 || (keys!=0 && std::abs(move)<=.05f)) return {keys,false};
    if (mapped!=0) return {std::clamp(move,-1.f,1.f),true};
    const float raw=stick(move);
    return {raw!=0 ? raw:keys,raw!=0};
}

// A key represents a request to keep turning. A stick represents a
// position. A steady partial deflection should give the same lock
// throughout a bend at constant speed and slip.
inline cage_car::KeyLock steering_lock(const PhysicsWorld::VehicleDesc& d,
                                      SteeringInput control,float& duration,float dt,
                                      float forward,float across,float peak) {
    duration=control.analog ? 0.f:hold(duration,control.value,dt);
    const float ramp=control.analog ? glm::smoothstep(.55f,1.f,std::abs(control.value)):
                                    glm::smoothstep(.55f,1.4f,std::abs(duration));
    const float speed=std::hypot(forward,across);
    const float slip=std::atan2(across,std::max(std::abs(forward),2.f))*
        glm::smoothstep(1.f,5.f,speed)*(forward<0 ? -1.f:1.f);
    cage_car::KeyLock k;
    k.speed=speed;
    k.wheelbase=std::abs(d.wheel_pos[2].z-d.wheel_pos[0].z);
    k.a_grip=(9.81f*d.grip+d.downforce*speed*speed/std::max(d.mass,1.f))*glm::mix(.80f,1.02f,ramp);
    k.held_ramp=ramp;
    k.peak_angle=peak;
    k.slip=slip;
    k.steer_in=control.value;
    k.max_steer=d.max_steer;
    return k;
}

} // namespace vibe::car_response
