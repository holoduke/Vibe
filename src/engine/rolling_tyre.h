#pragma once
#include "engine/physics_types.h"
#include "engine/wheel_history.h"
#include "engine/car_runout.h"
#include <glm/gtc/matrix_transform.hpp>

namespace vibe {
// Rigid wheels provide their nominal radius only.
inline float rolling_radius(const PhysVehicleState& state,int wheel,float nominal) {
    const float scale=state.rolling_scale[wheel];
    return scale>0 ? nominal*scale:nominal;
}

// Send the height relative to the nominal tread. The receiver can then
// rebuild the hub even when a puncture and the pose arrive out of order.
inline float remote_travel(float centre_travel,float nominal,float radius) {
    return centre_travel+(nominal-radius);
}

// Suspension here is the last received travel, independent of tyre size.
// Rebuild from it each time, never from a previously displaced wheel.
inline void place_remote_hub(PhysVehicleState& state,int w,glm::vec3 centre,float radius,
                             glm::vec3 shift,bool flat,float roll=0.f,const WheelHistory& history={},
                             glm::vec3 bend=glm::vec3(0)) {
    // Rebuild orientation too. A damage refresh or repair can arrive between poses.
    glm::mat4 m=state.body;
    if (w<2) m=glm::rotate(m,state.steer,glm::vec3(0,1,0));
    const float fold=history.fold_angle(centre.x);
    if (fold!=0) m=glm::rotate(m,fold,glm::vec3(0,0,1));
    state.wheel[w]=cage_car::Runout::pose(m,roll,cage_car::Runout::from_bend(bend));
    state.rolling_scale[w]=history.remote_scale(flat);
    centre.y+=state.suspension[w]-(radius-rolling_radius(state,w,radius));
    centre+=shift;
    state.wheel[w][3]=state.body*glm::vec4(centre,1);
}
}
