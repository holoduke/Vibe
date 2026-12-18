#pragma once
#include <algorithm>
#include <cmath>

namespace vibe {

// The standard tune remains the baseline outside an event. Track limits
// are deliberately narrow enough to keep the bump stops and ABS effective.
struct TrackSetup {
    bool active=false;
    float limit=0;
    float spring=1, bias=.60f, differential=2.2f, psi=30, wing=1;
    void change(int row,int steps) {
        switch (row) {
        case 0: spring=std::clamp(spring+.05f*steps,.8f,1.2f); break;
        case 1: bias=std::clamp(bias+.01f*steps,.52f,.68f); break;
        case 2: differential=std::clamp(differential+.2f*steps,1.f,4.f); break;
        case 3: psi=std::clamp(psi+steps,25.f,34.f); break;
        case 4: wing=std::clamp(wing+.1f*steps,.6f,1.4f); break;
        }
    }
    float brake_share(bool front,float rear_ratio) const {
        return active ? (1+rear_ratio)*(front ? bias:1-bias) : (front ? 1:rear_ratio);
    }
};
struct TyreReadout {
    float celsius=24, psi=30, wear=0, flat_mm=0;
};
struct Stint {
    TyreReadout tyre[4];
    float draft=0;
};

// A patch of abraded tread is fixed on the rotating carcass. Integrate
// sliding work during lock-up only. The contact unloads once per revolution.
struct FlatSpot {
    float depth=0, phase=0, angle=0;
    void step(float dt,float spin,float speed,float radius,float work,float load) {
        angle=std::remainder(angle+spin*dt,6.2831853f);
        if (std::abs(speed)<5 || std::abs(spin*radius)>.10f*std::abs(speed) || load<1 || work<=0) return;
        const float local=std::max(0.f,std::cos(angle-phase));
        const float cut=std::min(.001f,work/(load*5200.f));
        if (depth<=0 || local<.7f) phase=angle;
        depth=std::min(.011f,depth+cut);
    }
    float loss() const {
        if (depth<=0) return 0;
        const float q=std::max(0.f,(std::cos(angle-phase)-.85f)/.15f);
        return depth*q*q;
    }
};
} // namespace vibe
