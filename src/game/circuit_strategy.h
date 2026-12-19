#pragma once
#include "engine/track_setup.h"
#include <array>
#include <algorithm>
#include <cmath>

namespace vibe::game::race {
// Longitudinal bins wrap at the line. Seven strips cover the width
// of the asphalt. No terrain queries or allocations in the lap loop.
struct SurfaceHistory {
    struct Strip { float rubber=0,marbles=0,dry=0,last=0; };
    static constexpr int bins=256;
    std::array<std::array<Strip,7>,bins> sections{};
    float clock=0;
    void pass(TrackSetup& setup,float position,float width_offset,float distance,float slip,float rain) {
        const int row=std::clamp(int(position*bins),0,bins-1);
        const int lane=std::clamp(3+int(std::round(width_offset/1.9f)),0,6);
        auto& strip=sections[row][lane];
        const float wet=std::clamp(rain*1.5f,0.f,1.f);
        const float elapsed=std::max(0.f,clock-strip.last);
        strip.last=clock;
        strip.dry*=std::max(0.f,1-elapsed*(.001f+.075f*wet));
        strip.rubber*=std::max(0.f,1-elapsed*.001f*wet);
        setup.dry=strip.dry; setup.rubber=strip.rubber; setup.marbles=strip.marbles;
        if (distance<=0 || std::abs(width_offset)>6.7f) return;
        const float travel=std::min(distance,6.f);
        const float work=travel*(.0028f+.014f*std::clamp(slip,0.f,1.f));
        strip.rubber=std::min(1.f,strip.rubber+work*(1-wet));
        strip.dry=std::min(.89f,strip.dry+.011f*travel*(1-strip.dry));
        strip.marbles*=std::max(0.f,1-.08f*travel);
        for (int k:{lane-2,lane+2}) if (k>=0 && k<7) {
            auto& out=sections[row][k];
            out.marbles=std::min(1.f,out.marbles+.58f*work);
        }
    }
};

struct Strategy {
    TrackSetup tune;
    Stint live;
    float speed_factor=1, defence=0, recover=0, next_error=0;
    void start(TrackSetup config,int index,float wet) {
        *this={};
        tune=config;
        tune.active=true;
        tune.fuel=tune.tank;
        next_error=41.f+13.f*index;
        if (index>=0) {
            tune.compound=wet>.32f ? 2.f:float(index%2);
            tune.fuel=18.f+index;
        }
    }
    void run(float dt,float time,float speed,float wet,float behind,int index) {
        tune.fuel=std::max(0.f,tune.fuel-dt*std::max(0.f,live.fuel_flow));
        // A changing wake shifts the pressure centre while tucked in.
        tune.wake_side=std::sin(time*7.31f+index*2.f)*std::min(1.f,speed/24);
        if (index<0) return;
        float stress=0;
        for (auto& t:live.tyre)
            stress=std::max(stress,std::max(t.wear,std::clamp((t.celsius-108)/47.f,0.f,1.f)));
        // Commit to one defensive move before the overlap, then yield space.
        const float cover=behind>8 && behind<24 && speed>15 && stress<.74f ?
            (index%2 ? 1.14f:-1.14f):0.f;
        defence+=std::clamp(cover-defence,-dt*1.5f,dt*1.5f);
        if (time>=next_error && speed>22) {
            recover=.65f+stress;
            next_error=time+67.f+index*4.3f;
        }
        recover=std::max(0.f,recover-dt);
        speed_factor=1-.14f*stress-.12f*recover-.09f*live.nose-.15f*live.tail
            -(tune.compound==2 ? .05f*(1-wet):.26f*wet*(1-tune.dry));
    }
};

// One reference lap with speed, throttle and brake aligned by distance.
// Missed gates and reversing cannot overwrite a reference with a shortcut.
struct LapTrace {
    struct Point { float time=0,speed=0,gas=0,brake=0; };
    static constexpr int count=512;
    std::array<Point,count> now{},best{};
    int lap=0,last=-1;
    float reference=0,delta=0;
    bool comparable=false;
    void sample(int completed,float last_lap,float fraction,Point p,bool valid) {
        if (completed!=lap) {
            if (last>count-8 && last_lap>0 && (!reference || last_lap<reference)) {
                best=now; reference=last_lap;
            }
            now={}; last=-1; lap=completed; comparable=false;
        }
        const int k=std::clamp(int(fraction*count),0,count-1);
        if (!valid || k<=last) return;
        for (int i=last+1;i<=k;++i) now[i]=p;
        last=k;
        comparable=reference>0 && best[k].time>0;
        if (comparable) delta=p.time-best[k].time;
    }
};
} // namespace vibe::game::race
