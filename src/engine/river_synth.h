#pragma once
// Running water, made here: no recording. Sixteen seconds that loop. Three bands of noise - the body (120 - 500 Hz), the
// rush (400 - 1700 Hz) and the hiss (2.5 - 6 kHz) - each swelling and sinking on its own random walk, as eddies do; and
// the babble: some 700 bubbles a second, each a click that rings for only four or five of its own periods.
// (2026-12-22, the owner: "weird bleeps". It was 42 bubbles a second, each a rising tone of up to 0.12 s, 40 periods long,
//  far louder than the water round it - and the same ones again every 8 s. A bubble in a stream is damped within a few
//  periods and drowned among hundreds: no single one is heard as a note. tests/test_river_sound.cpp keeps it so.)
// The loop's last half second is cross-faded into its start, so played end to end there is no seam.
//
// write_wav() writes it as a 16-bit mono WAV at 44.1 kHz. water_fx.cpp (tick_river_sound) writes
// assets/sounds/river_loop.wav the first time the river is to be heard and the file is not
// there, and plays it as one source of the spatialiser on the course nearest the listener.
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <string>
#include <vector>

namespace vibe::river_synth {

constexpr int   kRate = 44100;
constexpr float kSeconds = 16.0f;
constexpr float kFade = 0.5f;

inline std::vector<int16_t> make() {
    const int n = int(kSeconds * float(kRate)), nf = int(kFade * float(kRate)), nt = n + nf;
    std::vector<float> s(static_cast<size_t>(nt), 0.0f);
    uint32_t rng = 0x9E3779B9u;
    auto rnd = [&]() { rng ^= rng << 13; rng ^= rng >> 17; rng ^= rng << 5; return float(rng >> 8) / 16777216.0f; };
    const float sr = float(kRate);
    // The noise bands: two one-pole low-passes and a high-pass each; the level a random walk eased toward a new aim.
    struct BandN { float lo, hi, gain, every, depth; };
    const BandN bands[3] = { { 120.0f, 500.0f, 3.0f, 1.3f, 0.45f }, { 400.0f, 1700.0f, 1.7f, 0.45f, 0.55f }, { 2500.0f, 6000.0f, 0.55f, 0.22f, 0.65f } };
    for (const BandN& B : bands) {
        const float al = 1.0f - std::exp(-6.2831853f * B.hi / sr), ah = 1.0f - std::exp(-6.2831853f * B.lo / sr);
        float l1 = 0.0f, l2 = 0.0f, h1 = 0.0f, lvl = 0.5f, aim = 0.5f;
        int left = 0;
        for (int i = 0; i < nt; ++i) {
            if (--left <= 0) { aim = rnd(); left = int(B.every * (0.5f + rnd()) * sr); }
            lvl += (aim - lvl) * (3.0f / (B.every * sr));
            l1 += al * (rnd() * 2.0f - 1.0f - l1); l2 += al * (l1 - l2); h1 += ah * (l2 - h1);
            s[size_t(i)] += (l2 - h1) * B.gain * (1.0f - B.depth + B.depth * lvl);
        }
    }
    // The babble: bubbles in flurries (where the water folds over a stone), small ones by far the most.
    const int nb = int((kSeconds + kFade) * 700.0f);
    float flurry = 0.5f, flurry_to = 0.5f;
    int at = 0;
    for (int b = 0; b < nb && at < nt; ++b) {
        if (b % 90 == 0) flurry_to = rnd();
        flurry += (flurry_to - flurry) * 0.03f;
        at += int(-std::log((std::max)(rnd(), 1e-6f)) * sr / 700.0f);
        const float f0 = 380.0f * std::pow(9.0f, rnd());               // 380 .. 3400 Hz
        const float r = rnd();
        const float amp = (0.02f + 0.11f * r * r * r) * (0.35f + 0.65f * flurry) * std::pow(f0 / 380.0f, -0.25f);
        const float dur = (1.1f + 0.7f * rnd()) / f0;                  // (to 1/e in one to two periods)
        const int len = int(dur * 5.0f * sr);
        const float ph0 = 6.2831853f * rnd();
        for (int i = 0; i < len && at + i < nt; ++i) {
            const float tt = float(i) / sr;
            s[size_t(at + i)] += amp * std::exp(-tt / dur) * (std::min)(1.0f, tt * f0 * 3.0f) * std::sin(ph0 + 6.2831853f * f0 * tt * (1.0f + 0.12f * tt / dur));
        }
    }
    // The seam: the tail beyond kSeconds faded into the start.
    for (int i = 0; i < nf; ++i) {
        const float k = float(i) / float(nf);
        s[size_t(i)] = s[size_t(i)] * k + s[size_t(n + i)] * (1.0f - k);
    }
    float peak = 1e-6f;
    for (int i = 0; i < n; ++i) peak = (std::max)(peak, std::abs(s[size_t(i)]));
    std::vector<int16_t> out(static_cast<size_t>(n));
    for (int i = 0; i < n; ++i) out[size_t(i)] = int16_t(std::lround(std::tanh(s[size_t(i)] / peak * 1.2f) * 26000.0f));
    return out;
}

// A BIG WATERFALL (2026-12-24): tons of water landing in a pool some metres down. No babble - no bubble is heard singly - but
// weight: a rumble from 25 Hz that beats as the surges land, the roar over it, and the spray's hiss, steadier than a brook's.
inline std::vector<int16_t> make_fall() {
    const int n = int(kSeconds * float(kRate)), nf = int(kFade * float(kRate)), nt = n + nf;
    std::vector<float> s(static_cast<size_t>(nt), 0.0f);
    uint32_t rng = 0x51A7E11Du;
    auto rnd = [&]() { rng ^= rng << 13; rng ^= rng >> 17; rng ^= rng << 5; return float(rng >> 8) / 16777216.0f; };
    const float sr = float(kRate);
    struct BandN { float lo, hi, gain, every, depth; };
    const BandN bands[5] = { { 25.0f, 80.0f, 11.0f, 0.22f, 0.70f }, { 60.0f, 190.0f, 6.0f, 0.55f, 0.45f }, { 180.0f, 700.0f, 2.6f, 0.40f, 0.30f }, { 600.0f, 2600.0f, 1.15f, 0.25f, 0.25f }, { 2600.0f, 9000.0f, 0.42f, 0.14f, 0.35f } };
    for (const BandN& B : bands) {
        const float al = 1.0f - std::exp(-6.2831853f * B.hi / sr), ah = 1.0f - std::exp(-6.2831853f * B.lo / sr);
        float l1 = 0.0f, l2 = 0.0f, h1 = 0.0f, lvl = 0.5f, aim = 0.5f;
        int left = 0;
        for (int i = 0; i < nt; ++i) {
            if (--left <= 0) { aim = rnd(); left = int(B.every * (0.5f + rnd()) * sr); }
            lvl += (aim - lvl) * (3.0f / (B.every * sr));
            l1 += al * (rnd() * 2.0f - 1.0f - l1); l2 += al * (l1 - l2); h1 += ah * (l2 - h1);
            s[size_t(i)] += (l2 - h1) * B.gain * (1.0f - B.depth + B.depth * lvl);
        }
    }
    for (int i = 0; i < nf; ++i) {
        const float k = float(i) / float(nf);
        s[size_t(i)] = s[size_t(i)] * k + s[size_t(n + i)] * (1.0f - k);
    }
    float peak = 1e-6f;
    for (int i = 0; i < n; ++i) peak = (std::max)(peak, std::abs(s[size_t(i)]));
    std::vector<int16_t> out(static_cast<size_t>(n));
    for (int i = 0; i < n; ++i) out[size_t(i)] = int16_t(std::lround(std::tanh(s[size_t(i)] / peak * 1.4f) * 26000.0f));
    return out;
}

inline bool write_wav(const std::string& path, const std::vector<int16_t>& pcm) {
    std::FILE* f = nullptr;
#ifdef _MSC_VER
    if (fopen_s(&f, path.c_str(), "wb") != 0) f = nullptr;
#else
    f = std::fopen(path.c_str(), "wb");
#endif
    if (!f) return false;
    const uint32_t data = uint32_t(pcm.size() * 2), riff = 36 + data, fmt = 16, rate = uint32_t(kRate), bytes = rate * 2;
    const uint16_t pcm_tag = 1, chans = 1, align = 2, bits = 16;
    std::fwrite("RIFF", 1, 4, f); std::fwrite(&riff, 4, 1, f); std::fwrite("WAVEfmt ", 1, 8, f); std::fwrite(&fmt, 4, 1, f);
    std::fwrite(&pcm_tag, 2, 1, f); std::fwrite(&chans, 2, 1, f); std::fwrite(&rate, 4, 1, f); std::fwrite(&bytes, 4, 1, f);
    std::fwrite(&align, 2, 1, f); std::fwrite(&bits, 2, 1, f); std::fwrite("data", 1, 4, f); std::fwrite(&data, 4, 1, f);
    const bool ok = std::fwrite(pcm.data(), 2, pcm.size(), f) == pcm.size();
    std::fclose(f);
    return ok;
}
inline bool write_wav(const std::string& path) { return write_wav(path, make()); }

}  // namespace vibe::river_synth
