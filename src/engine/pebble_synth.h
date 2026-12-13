#pragma once
// The sound of stones off a wheel (2026-12-13; engine/pebbles.h, vk_engine/vehicles/pebbles.cpp), made here: no recording.
//   * make_spray(): gravel thrown and landing - a few hundred small clicks a second, each a grain of noise a few
//     milliseconds long through its own band between 1.5 and 7 kHz, over a little hiss. Four seconds that loop (the last
//     half second faded into the first). Played louder with the number of stones in the air.
//   * make_ping(k): one stone against the arch liner or the body's sheet metal - a click and two or three short damped
//     tones (a thin panel rings high and dies in a few hundredths of a second). Three of them, k = 0..2: a dull knock on
//     the plastic liner, a tick, a brighter ring.
// pebbles.cpp writes assets/sounds/pebble_spray.wav and pebble_ping_<n>.wav the first time they are needed and missing.
#include "engine/tyre_synth.h"

#include <cmath>
#include <cstdint>
#include <string>
#include <vector>

namespace vibe::pebble_synth {

inline std::vector<int16_t> make_spray() {
    const int rate = tyre::kRate;
    const float seconds = 4.0f, fade = 0.5f;
    const int n_all = int((seconds + fade) * float(rate));
    std::vector<float> s(static_cast<size_t>(n_all), 0.0f);
    uint32_t r = 0x7F4A7C15u;
    auto noise = [&]() { r ^= r << 13; r ^= r >> 17; r ^= r << 5; return float(r) / 2147483648.0f - 1.0f; };
    auto uni = [&]() { return 0.5f + 0.5f * noise(); };
    // (the grains: 320 a second, each its own band, loudness and length)
    const int grains = int(320.0f * (seconds + fade));
    for (int g = 0; g < grains; ++g) {
        const int at = int(uni() * float(n_all - 1));
        const float hz = 1500.0f * std::pow(4.6f, uni());
        const float len = 0.0015f + 0.0045f * uni() * uni();
        const float amp = 0.25f + 0.75f * uni() * uni();
        const int n = int(len * float(rate));
        tyre::Band b;
        for (int i = 0; i < n * 3 && at + i < n_all; ++i) {
            const float env = std::exp(-float(i) / float(n));
            s[static_cast<size_t>(at + i)] += amp * env * b.run(noise(), hz, 2.2f) * 3.0f;
        }
    }
    // (the bed: the finest grit, a hiss)
    tyre::Band hb;
    for (int i = 0; i < n_all; ++i) s[static_cast<size_t>(i)] += 0.05f * hb.run(noise(), 5200.0f, 0.8f);
    const int n = int(seconds * float(rate)), nf = n_all - n;
    for (int i = 0; i < nf; ++i) {
        const float a = float(i) / float(nf);
        s[static_cast<size_t>(i)] = s[static_cast<size_t>(i)] * std::sin(a * 1.5707963f) + s[static_cast<size_t>(n + i)] * std::cos(a * 1.5707963f);
    }
    float peak = 1e-6f;
    for (int i = 0; i < n; ++i) peak = std::fmax(peak, std::fabs(s[static_cast<size_t>(i)]));
    std::vector<int16_t> out(static_cast<size_t>(n));
    for (int i = 0; i < n; ++i) out[static_cast<size_t>(i)] = int16_t(std::lround(std::tanh(s[static_cast<size_t>(i)] / peak * 1.6f) * 24000.0f));
    return out;
}

inline std::vector<int16_t> make_ping(int k) {
    const int rate = tyre::kRate;
    const float seconds = 0.16f;
    const int n = int(seconds * float(rate));
    std::vector<float> s(static_cast<size_t>(n), 0.0f);
    uint32_t r = 0x3C6EF372u + uint32_t(k) * 0x9E3779B9u;
    auto noise = [&]() { r ^= r << 13; r ^= r >> 17; r ^= r << 5; return float(r) / 2147483648.0f - 1.0f; };
    // (the panel's tones and how long they ring: plastic liner - low and dead; sheet metal - higher, a little longer)
    const float f[3][3]   = { { 620.0f, 1340.0f, 2450.0f }, { 1850.0f, 3100.0f, 4700.0f }, { 2600.0f, 4150.0f, 6800.0f } };
    const float dec[3]    = { 0.010f, 0.016f, 0.026f };
    const float click[3]  = { 0.9f, 0.7f, 0.5f };
    const int kk = k < 0 ? 0 : k > 2 ? 2 : k;
    tyre::Band cb;
    for (int i = 0; i < n; ++i) {
        const float t = float(i) / float(rate);
        float v = click[kk] * std::exp(-t / 0.0018f) * cb.run(noise(), 3800.0f, 0.7f) * 2.0f;
        for (int j = 0; j < 3; ++j)
            v += (j == 0 ? 0.8f : j == 1 ? 0.5f : 0.3f) * std::exp(-t / (dec[kk] / float(j + 1))) * std::sin(6.2831853f * f[kk][j] * t + float(j));
        s[static_cast<size_t>(i)] = v;
    }
    float peak = 1e-6f;
    for (float v : s) peak = std::fmax(peak, std::fabs(v));
    std::vector<int16_t> out(static_cast<size_t>(n));
    for (int i = 0; i < n; ++i) out[static_cast<size_t>(i)] = int16_t(std::lround(s[static_cast<size_t>(i)] / peak * 22000.0f));
    return out;
}

inline bool write_spray_wav(const std::string& path) { return tyre::write_wav(path, make_spray()); }
inline bool write_ping_wav(const std::string& path, int k) { return tyre::write_wav(path, make_ping(k)); }

}  // namespace vibe::pebble_synth
