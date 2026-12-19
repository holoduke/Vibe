#pragma once
#include <algorithm>
#include <cstddef>
#include <cstdint>

namespace vibe::car_review {
// Reserve the first visible fold and the closest earlier body shape.
// If the car entered the crash undamaged, its original mesh is already
// available, so retain the second stage of deformation instead. Leave
// two of the four existing buffers available for live double buffering.
inline int write_slot(int current,const uint32_t (&revision)[4],uint32_t impact) {
    int before=-1,first=-1,second=-1;
    if (impact) for (int i=0;i<4;++i) {
        if (!revision[i]) continue;
        if (revision[i]<impact) {
            if (before<0 || revision[i]>revision[before]) before=i;
        } else if (first<0 || revision[i]<revision[first]) {
            second=first;
            first=i;
        } else if (second<0 || revision[i]<revision[second]) second=i;
    }
    const int keep=before>=0 ? before:second;
    int next=(current+1)%4;
    while (next==first || next==keep) next=(next+1)%4;
    return next;
}

// Capture speeds up during a crash. Move between real sample times so
// stepping across that boundary never skips a damage revision.
struct Cursor {
    float time=0;
    bool paused=false;
    template<class Frames>
    bool update(const Frames& f,float dt,bool toggle,int step,bool jump,float impact) {
        if (f.size()<2) return false;
        if (toggle) paused=!paused;
        if (jump || step) {
            paused=true;
            if (jump) time=std::clamp(impact,f.front().time,f.back().time);
            else if (step<0) {
                auto i=std::lower_bound(f.begin(),f.end(),time,[](const auto& a,float t){return a.time<t;});
                time=(i==f.begin() ? i:i-1)->time;
            } else {
                auto i=std::upper_bound(f.begin(),f.end(),time,[](float t,const auto& a){return t<a.time;});
                time=i==f.end() ? f.back().time:i->time;
            }
        } else if (!paused) {
            time+=dt;
            if (time>=f.back().time) return false;
        }
        return true;
    }
    // At a sample boundary its damage and pose must agree, including
    // when the user stops on the last frame.
    template<class Frames>
    size_t index(const Frames& f) const {
        const auto i=std::upper_bound(f.begin(),f.end(),time,[](float t,const auto& a){return t<a.time;});
        return i==f.begin() ? 0:size_t(i-f.begin()-1);
    }
};

// The overview already shows the whole clip. Keep the speed trace
// centred on the first second of the impact, following the cursor
// when the driver steps outside it. A short clip uses its full span.
struct Window {
    float first,last;
    static Window around(float begin,float end,float now,float impact) {
        if (end-begin<=1.f) return {begin,end};
        const bool marked=impact>=begin && impact<=end;
        const float focus=marked ? std::clamp(impact-.25f,now-.90f,now-.10f):now-.5f;
        const float left=std::clamp(focus,begin,end-1.f);
        return {left,left+1.f};
    }
};
}
