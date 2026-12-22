#pragma once

#include <glm/glm.hpp>
#include <algorithm>
#include <cmath>

namespace vibe::launch_alarm {
constexpr float ignition = 3.f;
constexpr float after_liftoff = 12.f;

inline bool active(int stage, double flight) {
    return stage == 1 || (stage == 2 && flight < after_liftoff);
}

// Both the lamp core and the pool it casts use the rocket's clock. During a
// hold the count stops, so keep the beacons turning on the scene clock.
inline float pulse(int stage, float count, double flight, bool hold, float clock) {
    if (!active(stage,flight)) return 0.f;
    const float t = hold ? clock : stage == 1 ? -count : float(flight);
    const float phase = glm::fract(t * (t < -ignition || hold ? 1.f : 2.f));
    const float flash = 1.f - glm::smoothstep(.06f,.23f,std::min(phase,1.f-phase));
    const float fade = stage == 2 ? 1.f-glm::smoothstep(after_liftoff-1.f,after_liftoff,t) : 1.f;
    return (.035f+.965f*flash)*fade;
}

inline bool in_plume(glm::vec3 local) {
    return std::abs(local.y)<5.f && local.x*local.x + local.z*local.z < 32.f*32.f;
}

// Only query the crowd when crossing T-3 or waiting there. Peers mirror
// the launcher's hold until a countdown update releases it.
template<class Occupied>
bool advance(float& count,bool& hold,float dt,bool decide,Occupied occupied) {
    const bool previous=hold;
    if (decide && count>=ignition && count-dt<=ignition) hold=occupied();
    count=hold ? ignition : count-dt;
    return previous!=hold;
}
} // namespace vibe::launch_alarm
