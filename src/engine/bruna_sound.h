#pragma once
#include "engine/ambient_synth.h"

namespace vibe::volcano {
// The audio callback owns the filters. Only the pressure envelope crosses
// from the game thread, smoothed over 32 ms to avoid steps between frames.
struct VentSynth {
    static constexpr int kRate = 44100;
    std::atomic<float> pressure{0.f};
    VentSynth() {
        bass.band(61.f,1.05f,kRate);
        roar.band(173.f,.73f,kRate);
        hiss.band(1370.f,.65f,kRate);
    }
    size_t read(float* out, size_t frames) {
        const float target = pressure.load(std::memory_order_relaxed);
        for (size_t i=0;i<frames;++i) {
            level += (target-level)*(1.f/(.032f*kRate));
            const float low = bass.run(noise.pm())*(.63f+2.35f*level);
            const float mid = roar.run(noise.pm())*(.14f+.74f*level);
            const float high = hiss.run(noise.pm())*(.025f+.19f*level*level);
            const float v = low+mid+high;
            out[i] = v/(1.f+std::abs(v));
        }
        return frames;
    }
private:
    ambient_detail::Band bass, roar, hiss;
    ambient_detail::Noise noise;
    float level=0.f;
};
} // namespace vibe::volcano
