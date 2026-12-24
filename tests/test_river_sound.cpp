// RUNNING WATER HAS NO NOTES IN IT (engine/river_synth.h; 2026-12-22, the owner: "weird bleeps" by the river): no single bubble
// rings long enough over the water round it to be heard as a tone, and the loop has no seam.
#include "engine/river_synth.h"

#include <algorithm>
#include <catch2/catch_test_macros.hpp>
#include <cmath>
#include <vector>

using namespace vibe;

// How many times a second one narrow band (a sixth of an octave, 500 - 3000 Hz) stands 13 dB over its own usual level for 25 ms.
static float notes_a_second(const std::vector<float>& x, float sr) {
    const int hop = 256;                                            // 5.8 ms
    int notes = 0;
    for (float hz = 500.0f; hz < 3000.0f; hz *= 1.122f) {
        const float w = 6.2831853f * hz / sr, al = std::sin(w) / 17.0f, a0 = 1.0f + al;
        const float b = al / a0, a1 = -2.0f * std::cos(w) / a0, a2 = (1.0f - al) / a0;
        float x1 = 0, x2 = 0, y1 = 0, y2 = 0, e = 0;
        std::vector<float> level;
        for (size_t i = 0; i < x.size(); ++i) {
            const float y = b * (x[i] - x2) - a1 * y1 - a2 * y2;
            x2 = x1; x1 = x[i]; y2 = y1; y1 = y; e += y * y;
            if ((i + 1) % hop == 0) { level.push_back(e); e = 0.0f; }
        }
        std::vector<float> s = level;
        std::nth_element(s.begin(), s.begin() + long(s.size() / 2), s.end());
        const float over = 20.0f * s[s.size() / 2];
        int run = 0;
        for (float l : level) { run = l > over ? run + 1 : 0; if (run == 5) ++notes; }
    }
    return float(notes) / (float(x.size()) / sr);
}

TEST_CASE("the river's loop has no bleeps in it", "[river][sound]") {
    const std::vector<int16_t> pcm = river_synth::make();
    const float sr = float(river_synth::kRate);
    std::vector<float> x(pcm.size());
    for (size_t i = 0; i < x.size(); ++i) x[i] = float(pcm[i]) / 32768.0f;
    REQUIRE(x.size() == size_t(river_synth::kSeconds * sr));
    double e = 0.0;
    for (float v : x) e += double(v) * v;
    const float rms = float(std::sqrt(e / double(x.size())));
    CHECK(rms > 0.08f);
    CHECK(rms < 0.30f);
    CHECK(notes_a_second(x, sr) < 0.3f);
    // the measure does hear one: a bubble as they were, 40 periods of a rising tone, twice a second
    std::vector<float> y = x;
    for (size_t at = 4000; at + 5000 < y.size(); at += size_t(sr / 2))
        for (int i = 0; i < 5000; ++i) { const float t = float(i) / sr; y[at + size_t(i)] += 0.5f * std::exp(-t / 0.05f) * std::sin(6.2831853f * 1100.0f * t); }
    CHECK(notes_a_second(y, sr) > 1.0f);
    // the seam: the last sample to the first no further than neighbours go
    float most = 0.0f;
    for (size_t i = 1; i < x.size(); ++i) most = std::max(most, std::abs(x[i] - x[i - 1]));
    CHECK(std::abs(x.front() - x.back()) <= most);
}

TEST_CASE("a big fall's loop is weight, not babble, and has no seam", "[river][sound]") {
    const std::vector<int16_t> pcm = river_synth::make_fall();
    const float sr = float(river_synth::kRate);
    std::vector<float> x(pcm.size());
    for (size_t i = 0; i < x.size(); ++i) x[i] = float(pcm[i]) / 32768.0f;
    REQUIRE(x.size() == size_t(river_synth::kSeconds * sr));
    auto low_share = [&](const std::vector<float>& s) {      // (of its power, what is left under a 200 Hz low-pass)
        const float a = 1.0f - std::exp(-6.2831853f * 200.0f / sr);
        float l1 = 0.0f, l2 = 0.0f; double e = 0.0, all = 0.0;
        for (float v : s) { l1 += a * (v - l1); l2 += a * (l1 - l2); e += double(l2) * l2; all += double(v) * v; }
        return float(e / all);
    };
    double e = 0.0;
    for (float v : x) e += double(v) * v;
    const float rms = float(std::sqrt(e / double(x.size())));
    CHECK(rms > 0.10f);
    CHECK(rms < 0.35f);
    CHECK(notes_a_second(x, sr) < 0.3f);
    const std::vector<int16_t> brook = river_synth::make();
    std::vector<float> b(brook.size());
    for (size_t i = 0; i < b.size(); ++i) b[i] = float(brook[i]) / 32768.0f;
    CHECK(low_share(x) > 0.35f);
    CHECK(low_share(x) > 2.0f * low_share(b));
    float most = 0.0f;
    for (size_t i = 1; i < x.size(); ++i) most = std::max(most, std::abs(x[i] - x[i - 1]));
    CHECK(std::abs(x.front() - x.back()) <= most);
}
