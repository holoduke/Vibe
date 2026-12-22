#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <vector>

namespace vibe::sun_horizon {

// The terrain changes much less often than the direction of sunlight.
// Only the worker accesses this array during a bake. Ground outside the
// home tile has extra procedural inputs and must be sampled each bake.
struct HeightCache {
    std::vector<float> heights;
    uint32_t revision = ~0u, regions = ~0u, chart = ~0u;
    int age = 7200;
    bool valid = false;

    bool changed(uint32_t rev, uint32_t overlays, uint32_t serial) const {
        return revision != rev || regions != overlays || chart != serial;
    }

    bool refresh(uint32_t rev, bool reusable, uint32_t overlays, uint32_t serial) {
        const bool rebuild = !valid || !reusable || changed(rev, overlays, serial) || age >= 7200;
        regions = overlays;
        chart = serial;
        valid = reusable;
        revision = rev;
        if (rebuild) age = 0;
        return rebuild;
    }
};

// For one light direction every row (or column) has the same interpolation
// taps. Keep the two lines in cache, especially for the column sweep where
// adjacent heights in the image are a whole scanline apart.
template<int N>
void sweep(const float* ground, float* shadow, float cell, float x, float y, float z) {
    const bool columns = std::abs(x) >= std::abs(z);
    const float major = columns ? x : z;
    const float scale = std::abs(major);
    if (y <= 0.f || scale < 1e-4f) {
        std::copy_n(ground, size_t(N)*N, shadow);
        return;
    }
    const float off = (columns ? z : x) / scale;
    const float rise = cell * y / scale;
    struct Tap { int index; float weight; };
    std::array<Tap, N> taps;
    for (int i = 0; i < N; ++i) {
        const float u = float(i) + off;
        const int base = int(std::floor(u));
        taps[i] = {base, u - float(base)};
    }
    std::array<float, N> a, b;
    float* prev = a.data();
    float* next = b.data();
    const int stride = columns ? N : 1;
    for (int n = 0; n < N; ++n) {
        const int line = major > 0.f ? N - 1 - n : n;
        const int start = columns ? line : line * N;
        for (int i = 0; i < N; ++i) {
            const int pos = start + i * stride;
            const auto [k, t] = taps[i];
            float h = ground[pos];
            if (n && k >= 0 && k + 1 < N)
                h = std::max(h, prev[k] * (1.f - t) + prev[k+1] * t - rise);
            shadow[pos] = next[i] = h;
        }
        std::swap(prev, next);
    }
}

} // namespace vibe::sun_horizon
