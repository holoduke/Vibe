#pragma once
// The leaf atlas is already the projection of the twigs. Bake it once,
// independently of how many procedural trees and mesh LODs reference it.
#include "../../third_party/ommlod/micro_index.h"
#include <algorithm>
#include <cstdint>
#include <vector>

namespace vibe::leaf_coverage {

constexpr unsigned cells = 16, halves = cells * 2;
constexpr unsigned clear = 0, test_miss = 2, test_hit = 3;

struct Bake {
    std::vector<uint8_t> bytes;
    uint32_t holes = 0, covered = 0;
    uint32_t stride() const { return uint32_t(bytes.size()) / halves; }
    unsigned state(unsigned half, unsigned i) const {
        return (bytes[half * stride() + i / 4] >> (2 * (i % 4))) & 3;
    }
};

// leaf_rt.glsl uses mip 1.5. Approximate the distant binary coverage with
// filtered mip 2. A separate occupancy test pads the whole triangle, so the
// near path can still sample the original atlas at every uncertain hit.
inline Bake bake(const std::vector<uint8_t>& rgba, int width, int height, unsigned level) {
    Bake result;
    if (level < 2 || level > 9 || width <= 0 || height <= 0 || width % 16 || height % 16 ||
        size_t(width) * size_t(height) * 4 != rgba.size()) return result;
    const int w = width / 16, h = height / 16;
    const unsigned count = 1u << (2 * level);
    result.bytes.resize(halves * count / 4);
    std::vector<unsigned> alpha(size_t(w) * h);
    // Area sums of occupied 4x4 blocks make the padded test constant-time.
    std::vector<unsigned> sums(size_t(w+1) * (h+1));
    // The source tile changes. The hardware microtriangle layout does not.
    struct Footprint { float point[3][2]; };
    std::vector<Footprint> layout(count);
    for (unsigned i=0;i<count;++i) ommlod::micro2bary(i,level,layout[i].point);
    for (unsigned cell = 0; cell < cells; ++cell) {
        const int ox = int(((cell >> 2) & 1) * 2 + (cell & 1)) * w * 4;
        const int oy = int(((cell >> 1) & 1) + (cell >> 3) * 2) * h * 4;
        for (int y = 0; y < h; ++y) {
            unsigned row = 0;
            for (int x = 0; x < w; ++x) {
                unsigned a = 0;
                for (int dy = 0; dy < 4; ++dy) {
                    const auto* p = &rgba[(size_t(oy + y*4 + dy) * width + ox + x*4) * 4 + 3];
                    a += p[0] + p[4] + p[8] + p[12];
                }
                alpha[y*w+x] = a;
                row += a != 0;
                sums[(y+1)*(w+1)+x+1] = sums[y*(w+1)+x+1] + row;
            }
        }
        auto filtered = [&](float u, float v) {
            float x = std::clamp(u * w - .5f, 0.f, float(w-1));
            float y = std::clamp(v * h - .5f, 0.f, float(h-1));
            int a = int(x), b = std::min(w-1, a+1);
            auto scan = [&](int j) {
                return float(alpha[j*w+a]) * (1-(x-a)) + float(alpha[j*w+b]) * (x-a);
            };
            return scan(int(y)) * (1-(y-int(y))) + scan(std::min(h-1, int(y)+1)) * (y-int(y));
        };
        for (unsigned odd = 0; odd < 2; ++odd) {
            const unsigned half = cell*2 + odd;
            for (unsigned i = 0; i < count; ++i) {
                const auto& b=layout[i].point;
                int x0=w, y0=h, x1=0, y1=0;
                float u=0, v=0;
                for (const auto& corner : b) {
                    const float sum = corner[0]+corner[1];
                    const float s = std::clamp(odd ? corner[0] : sum, .006f, .994f);
                    const float t = 1.f - std::clamp(odd ? sum : corner[1], .006f, .994f);
                    u += s; v += t;
                    x0 = std::min(x0, int(s*w)); y0 = std::min(y0, int(t*h));
                    x1 = std::max(x1, int(s*w)); y1 = std::max(y1, int(t*h));
                }
                x0 = std::max(x0-1, 0); y0 = std::max(y0-1, 0);
                x1 = std::min(x1+2, w); y1 = std::min(y1+2, h);
                const auto at = [&](int x, int y) { return sums[y*(w+1)+x]; };
                if (at(x1,y1) + at(x0,y0) == at(x0,y1) + at(x1,y0)) {
                    ++result.holes;
                    continue;
                }
                const bool hit = filtered(u/3, v/3) > .33f * (16 * 255);
                result.covered += hit;
                result.bytes[half * (count/4) + i/4] |= uint8_t((hit ? test_hit : test_miss) << (2*(i%4)));
            }
        }
    }
    return result;
}

} // namespace vibe::leaf_coverage
