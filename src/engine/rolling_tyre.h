#pragma once
#include "engine/physics_types.h"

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
                             glm::vec3 shift,bool flat) {
    state.rolling_scale[w]=flat ? .72f:1.f;
    centre.y+=state.suspension[w]-(radius-rolling_radius(state,w,radius));
    centre+=shift;
    state.wheel[w][3]=state.body*glm::vec4(centre,1);
}
}
