#pragma once
#include "engine/car_voice.h"
#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstddef>
#include <cstdint>

namespace vibe::tyre {

// Game thread. Speeds are magnitudes at the contact patch, in m/s.
// The soft scrub starts before a tyre leaves a visible mark. Require
// both appreciable slip and actual sliding speed to keep parking quiet.
struct Scrub {
    float rub=0, squeal=0, lock=0, spin=0, speed=0;
    static float rise(float a,float b,float x) {
        const float t=std::clamp((x-a)/(b-a),0.f,1.f);
        return t*t*(3-2*t);
    }
    static Scrub contact(bool pavement,float angle,float lateral,float forward,float tread) {
        if (!pavement) return {};
        const float slip=std::abs(tread-forward);
        const float ratio=slip/std::max(forward,4.f);
        const float side=rise(.095f,.205f,angle)*rise(.8f,2.1f,lateral);
        const float along=rise(.075f,.18f,ratio)*rise(1.1f,3.8f,slip);
        const float slide=rise(.17f,.315f,angle)*rise(1.4f,3.5f,lateral);
        const float skid=rise(.14f,.38f,ratio)*rise(2.1f,6.f,slip);
        return {std::max(side,along),std::max(slide,skid),
                tread<forward ? skid:0.f,tread>forward ? skid:0.f,
                rise(0,22,std::max(lateral,slip))};
    }
    // Keep the dominant tyre's character, including a one-wheel lock.
    void include(const Scrub& wheel) {
        if (wheel.rub+wheel.squeal>rub+squeal) *this=wheel;
    }
};

// One continuous noise source per axle. Lock-up adds low flutter,
// spinning rubber has a higher resonance and a wet surface favours hiss.
class Voice {
public:
    static constexpr int rate=44100;
    explicit Voice(bool front) : base_(front ? 1000.f:825.f), rng_(front ? 98591u:198733u) {
        scuff_.band(front ? 820.f:620.f,.92f,rate);
        hiss_.band(3400.f,.85f,rate);
        flutter_.band(145.f,1.3f,rate);
    }
    void set(const Scrub& s,float wet) {
        wet=std::clamp(wet,0.f,1.f);
        rub_.store(s.rub*(1-.28f*wet),std::memory_order_relaxed);
        sing_.store(s.squeal*(1-.72f*wet),std::memory_order_relaxed);
        skid_.store(s.lock,std::memory_order_relaxed);
        spray_.store(s.rub*wet,std::memory_order_relaxed);
        pitch_.store(1+.15f*s.speed+.13f*s.spin-.22f*s.lock,std::memory_order_relaxed);
    }
    size_t read(float* out,size_t frames) {
        const float rub=rub_.load(std::memory_order_relaxed),sing=sing_.load(std::memory_order_relaxed);
        const float skid=skid_.load(std::memory_order_relaxed),spray=spray_.load(std::memory_order_relaxed);
        const float pitch=pitch_.load(std::memory_order_relaxed);
        for (size_t i=0;i<frames;++i) {
            // Re-tune at a fixed sample interval independent of callback size.
            if ((tick_++ & 31u)==0) {
                wander_+=.034f*(noise()-wander_);
                const float f=base_*(pitch_s_+.19f*wander_);
                rubber_.band(f,28.f,rate);
                edge_.band(f*1.94f,16.f,rate);
            }
            follow(rub_s_,rub);
            follow(sing_s_,sing);
            follow(skid_s_,skid);
            follow(spray_s_,spray);
            pitch_s_+=(pitch-pitch_s_)*.00085f;
            const float n=noise();
            const float tone=1.48f*rubber_.run(n)+.48f*edge_.run(n);
            const float hiss=hiss_.run(n);
            const float scuff=.19f*scuff_.run(n)+.039f*hiss;
            const float v=rub_s_*scuff+sing_s_*tone+.50f*skid_s_*flutter_.run(n)+.11f*spray_s_*hiss;
            out[i]=std::clamp(v*(1.f+.72f*wander_),-.75f,.75f);
        }
        return frames;
    }
private:
    static void follow(float& value,float target) {
        // 22 ms attack and 65 ms release. Settle to exact silence.
        value+=(target-value)*(target>value ? .00103f:.00035f);
        if (value<1.e-6f && target==0) value=0;
    }
    float noise() { rng_=1664525u*rng_+1013904223u; return float(int32_t(rng_))/2147483648.f; }
    std::atomic<float> rub_{0},sing_{0},skid_{0},spray_{0},pitch_{1};
    float rub_s_=0,sing_s_=0,skid_s_=0,spray_s_=0,pitch_s_=1,wander_=0;
    car_voice::Biquad scuff_,hiss_,flutter_,rubber_,edge_;
    float base_;
    uint32_t rng_,tick_=0;
};
} // namespace vibe::tyre
