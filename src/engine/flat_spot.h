#pragma once
#include <algorithm>
#include <cmath>

namespace vibe {
// A locked tyre wears the tread at the contact patch. A later lock-up
// at another angle must not move the old scar or add its depth twice.
struct FlatSpot {
    static constexpr int sectors=12;
    float mm[sectors]{};
    float phase=0; // position under the axle in sectors, wrapped to [0,12)
    float peak=0;

    void seed(float depth_mm) {
        *this={};
        peak=mm[0]=depth_mm;
    }
    bool valid() const {
        if (!(phase>=0 && phase<sectors && peak>=0 && peak<=11.01f)) return false;
        float largest=0;
        for (float d:mm) {
            if (!(d>=0 && d<=peak)) return false;
            largest=std::max(largest,d);
        }
        return largest==peak;
    }
    void rotate(float dt,float spin) {
        if (peak<=0) return;
        phase+=spin*dt*(sectors/6.2831853f);
        phase-=sectors*std::floor(phase/sectors);
        if (!(phase>=0 && phase<sectors)) phase=0;
    }
    void step(float dt,float spin,float speed,float radius,float work,float load) {
        rotate(dt,spin);
        if (std::abs(speed)<5 || std::abs(spin*radius)>.10f*std::abs(speed) || load<1 || work<=0) return;
        const int i=int(phase+.5f)%sectors;
        const float cut=std::min(1.f,work/(load*5.2f));
        mm[i]=std::min(11.f,mm[i]+cut);
        peak=std::max(peak,mm[i]);
    }
    float loss() const {
        if (peak<=0) return 0;
        const int i=int(phase);
        const float t=phase-i;
        // A smooth transition avoids a step in spring load at a sector edge.
        return .001f*std::lerp(mm[i],mm[(i+1)%sectors],t*t*(3-2*t));
    }
};
}
