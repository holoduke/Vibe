#pragma once
// Offline mono Foley generator. The player loads the resulting samples at startup.
#include "engine/footsteps.h"
#include "engine/glass_synth.h"

namespace vibe::step_synth {

using glass_synth::kRate;
using glass_synth::Rng;

// Noise through a one-pole low-pass at `hz`, with a rise of `rise` s and a fall of `tau` s.
inline void swish(std::vector<float>& out, Rng& r, float t0, float rise, float tau, float amp, float hz) {
    const int i0 = std::max(0, int(t0 * float(kRate)));
    const int n = int((rise + tau * 6.0f) * float(kRate));
    const float k = 1.0f - std::exp(-6.2831853f * hz / float(kRate));
    float lp = 0.0f, lp2 = 0.0f;
    for (int i = 0; i < n && size_t(i0 + i) < out.size(); ++i) {
        const float t = float(i) / float(kRate);
        lp += (r.pm() - lp) * k; lp2 += (lp - lp2) * k;
        const float env = t < rise ? t / rise : std::exp(-(t - rise) / tau);
        out[size_t(i0 + i)] += amp * env * lp2 * 2.5f;
    }
}

inline std::vector<int16_t> render(footsteps::Surface surface, int v) {
    struct Layer {
        float heel, toe, rustle, cutoff, grain, decay, level;
        int particles;
    };
    constexpr Layer profile[] = {
        {.66f,.39f,.35f,4100,.15f,.022f,.52f,15}, // paving
        {.19f,.17f,.96f,2250,.08f,.049f,.43f,27}, // grass
        {.33f,.21f,.54f,3350,.29f,.038f,.49f,60}, // gravel
        {.18f,.12f,.78f,1670,.08f,.057f,.41f,86}, // sand
        {.13f,.11f,.88f,3240,.14f,.042f,.44f,105}, // snow
        {.70f,.47f,.24f,4600,.04f,.022f,.50f,5} // floors
    };
    const Layer p = profile[surface];
    std::vector<float> f(kRate*42/100,0.f);
    Rng r{0x5C893087u + uint32_t(v+surface*4)*0x9E3779B9u};
    const float h = r.range(.012f,.026f), toe = h+r.range(.051f,.086f);
    const float tuning = r.range(.89f,1.10f);
    // Cloth, heel contact, sole compression, toe and release.
    swish(f,r,0,.015f,.034f,.17f,1180.f);
    for (int i=0;i<2;++i) {
        float time = i ? toe : h, level = i ? p.toe : p.heel;
        swish(f,r,time,.0015f,.014f,level*2.7f,820.f);
        swish(f,r,time,.0006f,.004f,level*.48f,p.cutoff*1.35f);
        glass_synth::ring(f,time,(i?143:99)*tuning,.014f,level*.37f);
        glass_synth::ring(f,time+.002f,(i?247:185)*tuning,.011f,level*.16f);
        swish(f,r,time+.003f,.014f,p.decay,p.rustle*(i?.79f:1.f),p.cutoff);
    }
    for (int i=0;i<p.particles;++i) {
        float t = h + .148f*r.next();
        float envelope = .4f + .6f*std::exp(-std::abs(t-toe)*28.f);
        swish(f,r,t,.0006f,r.range(.001f,.005f),p.grain*envelope,r.range(.44f,1.42f)*p.cutoff);
    }
    if (surface==footsteps::Grass || surface==footsteps::Sand)
        swish(f,r,toe+.032f,.018f,.034f,p.rustle*.52f,p.cutoff*.85f);
    if (surface==footsteps::Floor) {
        // Short room returns, kept well below the direct contact.
        for (int lag : {755,1308,2093})
            for (int i=int(f.size())-1; i>=lag; --i) f[i]+=f[i-lag]*(103.f/lag);
    }
    return glass_synth::to_pcm(f,p.level);
}
} // namespace vibe::step_synth
