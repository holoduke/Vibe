#pragma once
#include "engine/cage_car.h"
#include "engine/car_response.h"

namespace vibe::car_response {

// Window already applied the player's dead zone and response curve
// to CarPad::steer. A consumed move axis stays consumed, even if the
// controller is still held. Retain the old arbitration with a held key.
inline SteeringInput driver_axis(float keys,float move,float mapped) {
    if (move==0 || (keys!=0 && std::abs(move)<=.05f)) return {keys,false};
    if (mapped!=0) return {std::clamp(move,-1.f,1.f),true};
    const float raw=stick(move);
    return {raw!=0 ? raw:keys,raw!=0};
}

// The same nominal lateral acceleration as the speed-sensitive lock.
// A race car can carry more yaw at speed thanks to its downforce.
inline float cornering_accel(const PhysicsWorld::VehicleDesc& d,float speed) {
    return 9.81f*d.grip+d.downforce*speed*speed/std::max(d.mass,1.f);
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
    k.a_grip=cornering_accel(d,speed)*glm::mix(.80f,1.02f,ramp);
    k.held_ramp=ramp;
    k.peak_angle=peak;
    k.slip=slip;
    k.steer_in=control.value;
    k.max_steer=d.max_steer;
    return k;
}

// When rotation outruns the tyres, the normal high-speed rack can
// spend most of the catch going back through centre. Speed it up only
// while the driver steers into the slip and the tail is still coming
// round. Leave 45% above steady cornering for normal transients.
inline float recovery_rate(const PhysicsWorld::VehicleDesc& d,const cage_car::KeyLock& k,
                           float forward,float yaw,float pedal) {
    if (forward<=5.f || std::abs(k.slip)<=.07f || yaw*k.slip<=0.f || k.steer_in*k.slip<=0.f) return 1.f;
    const float limit=cornering_accel(d,k.speed)/std::max(k.speed,5.f);
    const float spin=glm::smoothstep(.02f,.80f,std::abs(yaw)-1.45f*limit);
    const float slide=glm::smoothstep(.07f,.25f,std::abs(k.slip));
    const float input=glm::smoothstep(.06f,.55f,std::abs(k.steer_in));
    const float lift=1.f-glm::smoothstep(.35f,.85f,pedal);
    return 1.f+.90f*slide*spin*input*lift*glm::smoothstep(5.f,20.f,forward);
}

} // namespace vibe::car_response
