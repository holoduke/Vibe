#pragma once
// THE MEGALODON'S SOUNDS (2026-12-25), made here, no recording (16-bit mono, river_synth::write_wav; written to assets/sounds
// when missing, vk_engine/people/megalodon_fx.cpp). A shark has no voice: what one hears is the water it moves and one's own fear.
//   dread()  16 s that loop: two tones a hair apart at 34 and 51 Hz that beat, a slow swell of pressure, a far groan.
//   rush()   the strike: a wall of water coming - noise that opens from 60 Hz up to 900 in 1.6 s, then the jaws: a crack and a boom.
//   crash()  fifty tons fall into the sea: a slap, a deep boom, the splash, the rain of drops after it.
//   heart()  one beat of a heart as its owner hears it under water: two thuds.
#include "engine/river_synth.h"

namespace vibe::mega_synth {
constexpr float kSr = float(river_synth::kRate);
struct Rnd { uint32_t s; float operator()() { s ^= s << 13; s ^= s >> 17; s ^= s << 5; return float(s >> 8) / 8388608.0f - 1.0f; } };

inline std::vector<int16_t> finish(std::vector<float>& s, float drive, float level) {
    float peak = 1e-6f;
    for (float v : s) peak = (std::max)(peak, std::abs(v));
    std::vector<int16_t> out(s.size());
    for (size_t i = 0; i < s.size(); ++i) out[i] = int16_t(std::lround(std::tanh(s[i] / peak * drive) / std::tanh(drive) * level * 32000.0f));
    return out;
}
inline float bump(float t, float at, float rise, float fall) { return t < at ? std::exp(-(at - t) / rise) : std::exp(-(t - at) / fall); }

inline std::vector<int16_t> dread() {
    const int n = int(16.0f * kSr);
    std::vector<float> s(static_cast<size_t>(n));
    constexpr float w = 6.2831853f;
    for (int i = 0; i < n; ++i) {
        const float t = float(i) / kSr;
        // (every rate a whole number of turns in the 16 s: no seam)
        const float swell = 0.55f + 0.45f * std::sin(w * t * 2.0f / 16.0f - 1.2f), slow = 0.5f + 0.5f * std::sin(w * t * 3.0f / 16.0f);
        float v = std::sin(w * 34.0f * t) + std::sin(w * 34.375f * t + 0.7f) + 0.7f * std::sin(w * 51.0f * t + 1.9f) + 0.6f * std::sin(w * 51.5f * t);
        v += 0.35f * slow * std::sin(w * 68.125f * t + 2.0f * std::sin(w * t * 5.0f / 16.0f));
        // (the groan: a tone that sinks, twice in the loop, with the rough edge of something huge)
        for (float at : { 5.0f, 12.2f }) {
            const float g = t - at;
            if (g < -1.2f || g > 3.0f) continue;
            const float e = std::exp(-0.5f * (g - 0.4f) * (g - 0.4f) / 0.45f), ph = w * (92.0f * g - 6.5f * g * g);
            v += e * 1.1f * (std::sin(ph) + 0.5f * std::sin(2.0f * ph + 0.4f) + 0.28f * std::sin(3.0f * ph)) * (0.7f + 0.3f * std::sin(w * 11.0f * g));
        }
        s[size_t(i)] = v * swell;
    }
    return finish(s, 1.3f, 0.85f);
}

inline std::vector<int16_t> rush() {
    const int n = int(3.2f * kSr);
    std::vector<float> s(static_cast<size_t>(n));
    Rnd r{ 0xB16B00F5u }; float l1 = 0.0f, l2 = 0.0f, h = 0.0f, c1 = 0.0f;
    for (int i = 0; i < n; ++i) {
        const float t = float(i) / kSr, u = std::clamp(t / 1.6f, 0.0f, 1.0f), e = t < 1.6f ? u * u * u : std::exp(-(t - 1.6f) / 0.35f);
        const float a = 1.0f - std::exp(-6.2831853f * (60.0f + 900.0f * u * u) / kSr), x = r();
        l1 += a * (x - l1); l2 += a * (l1 - l2); h += 0.004f * (l2 - h);
        float v = (l2 - h) * 5.0f * e;
        v += 0.9f * std::sin(6.2831853f * (38.0f * t + 9.0f * t * t)) * e;
        const float k = t - 1.6f;
        if (k > 0.0f) {      // the jaws
            c1 += 0.35f * (x - c1);
            v += 2.4f * c1 * std::exp(-k / 0.012f) + 2.6f * std::sin(6.2831853f * (48.0f * k + 1.6f * (1.0f - std::exp(-k / 0.05f)))) * std::exp(-k / 0.28f);
        }
        s[size_t(i)] = v;
    }
    return finish(s, 1.6f, 0.95f);
}

inline std::vector<int16_t> crash() {
    const int n = int(6.0f * kSr);
    std::vector<float> s(static_cast<size_t>(n));
    Rnd r{ 0x5EA5EA11u }; float a1 = 0.0f, a2 = 0.0f, b1 = 0.0f, d1 = 0.0f;
    for (int i = 0; i < n; ++i) {
        const float t = float(i) / kSr, x = r();
        a1 += 0.05f * (x - a1); a2 += 0.05f * (a1 - a2);
        b1 += 0.25f * (x - b1); d1 += 0.6f * (x - d1);
        float v = 3.2f * std::sin(6.2831853f * (36.0f * t + 2.2f * (1.0f - std::exp(-t / 0.09f)))) * std::exp(-t / 0.55f) * (std::min)(1.0f, t * 200.0f);      // the boom
        v += 2.2f * b1 * std::exp(-t / 0.05f);                                                        // the slap
        v += 9.0f * a2 * bump(t, 0.35f, 0.12f, 0.95f) + 2.0f * b1 * bump(t, 0.45f, 0.15f, 0.70f);     // the splash
        v += 0.42f * (x - d1) * bump(t, 1.5f, 0.45f, 1.05f) * (0.6f + 0.4f * std::abs(a1) * 12.0f);   // the drops
        s[size_t(i)] = v * (std::min)(1.0f, (6.0f - t) * 2.0f);
    }
    return finish(s, 1.7f, 0.95f);
}

inline std::vector<int16_t> heart() {
    const int n = int(0.7f * kSr);
    std::vector<float> s(static_cast<size_t>(n));
    for (int i = 0; i < n; ++i) {
        const float t = float(i) / kSr;
        auto thud = [&](float at, float f, float d) { const float k = t - at; return k < 0.0f ? 0.0f : (std::min)(1.0f, k * 90.0f) * std::exp(-k / d) * std::sin(6.2831853f * (f * k + 0.5f * (1.0f - std::exp(-k / 0.03f)))); };
        s[size_t(i)] = thud(0.01f, 46.0f, 0.075f) + 0.65f * thud(0.27f, 56.0f, 0.055f);
    }
    return finish(s, 1.4f, 0.9f);
}
}  // namespace vibe::mega_synth
