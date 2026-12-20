#pragma once
#include "engine/flat_spot.h"
#include <algorithm>
#include <cmath>

namespace vibe {

// The standard tune remains the baseline outside an event. Track limits
// are deliberately narrow enough to keep the bump stops and ABS effective.
struct TrackSetup {
    bool active=false;
    float limit=0;
    float spring=1, bias=.60f, differential=2.2f, psi=30, wing=1;
    float abs_level=3, tc=2, preload=40, coast=1, tank=40, compound=0;
    float fuel=-1, rubber=0, marbles=0, dry=0, wake_side=0; // negative disables fuel accounting
    static constexpr int rows=11;
    void change(int row,int steps) {
        switch (row) {
        case 0: spring=std::clamp(spring+.05f*steps,.8f,1.2f); break;
        case 1: bias=std::clamp(bias+.01f*steps,.52f,.68f); break;
        case 2: differential=std::clamp(differential+.2f*steps,1.f,4.f); break;
        case 3: psi=std::clamp(psi+steps,25.f,34.f); break;
        case 4: wing=std::clamp(wing+.1f*steps,.6f,1.4f); break;
        case 5: abs_level=std::clamp(abs_level+steps,0.f,6.f); break;
        case 6: tc=std::clamp(tc+steps,0.f,6.f); break;
        case 7: preload=std::clamp(preload+10*steps,0.f,160.f); break;
        case 8: coast=std::clamp(coast+.1f*steps,0.f,2.f); break;
        case 9: tank=std::clamp(tank+5*steps,5.f,90.f); break;
        case 10: compound=std::clamp(compound+steps,0.f,2.f); break;
        }
    }
    float brake_share(bool front,float rear_ratio) const {
        return active ? (1+rear_ratio)*(front ? bias:1-bias) : (front ? 1:rear_ratio);
    }
};
struct TyreReadout {
    float celsius=24, psi=30, wear=0, flat_mm=0;
    float inner=24, middle=24, outer=24, carcass=24, load=0, slip=0, disc=24;
    // Fraction of the available tyre force in the steered wheel frame.
    // Positive along drives the car and positive across pulls to the right.
    float along=0, across=0, sliding=0;
};
struct Stint {
    TyreReadout tyre[4];
    float draft=0;
    float front_n=0, rear_n=0, torque=0, cut=0, brake_release=0, fuel_flow=0;
    float nose=0, tail=0, floor=0;
};

} // namespace vibe
