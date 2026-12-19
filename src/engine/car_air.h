#pragma once
#include "engine/track_setup.h"

namespace vibe::air {
struct Load { float front, rear, drag; };
// Coefficients include air density and reference area. Baseline balance
// follows the static axle loads. Heave and pitch change floor suction.
inline Load forces(float down,float drag,float speed,float front_share,float front_travel,
                   float rear_travel,float draft,float nose,float tail,float floor,
                   const TrackSetup& setup) {
    const float wing=setup.active ? setup.wing:1.f;
    float base=down+(setup.active ? .24f*wing:0.f);
    const float q=speed*speed;
    const float heave=std::clamp(.5f*(front_travel+rear_travel),-.07f,.06f);
    const float pitch=std::clamp((front_travel-rear_travel)*1.25f,-.055f,.055f);
    // Flow separates at the bump stops. Most road cars have no tunnel.
    const float gap=std::clamp((heave-.038f)*47.f,0.f,1.f);
    const float floor_share=std::clamp(down*.14f,0.f,.44f);
    const float suction=floor_share*(1-floor)*(1+heave*2.7f-.61f*gap*gap);
    const float balance=std::clamp(front_share+pitch-.09f*(wing-1),.2f,.8f);
    const float dirty=std::clamp(draft*(1+.14f*setup.wake_side),0.f,1.f);
    const float front=q*base*balance*((1-floor_share)*(1-.83f*nose)+suction)*(1-.38f*dirty);
    const float rear=q*base*(1-balance)*((1-floor_share)*(1-.90f*tail)+suction)*(1-.14f*dirty);
    return {front,rear,(drag+(setup.active ? .042f*wing*wing:0.f)+.09f*nose+.05f*tail)*(1-.34f*draft)};
}
inline float surface(const TrackSetup& t,float water,float wear) {
    if (!t.active) return 1;
    float compound=t.compound==1 ? 1.035f-.11f*wear:t.compound==2 ? .89f+.26f*water:1.f;
    return compound*(1.f+t.rubber*(.055f-.135f*water)-.15f*t.marbles);
}
} // namespace vibe::air
