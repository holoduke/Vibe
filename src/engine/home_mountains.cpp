#include "engine/home_mountains.h"
#include "engine/range.h"
#include "engine/volcano.h"
#include <algorithm>
#include <cmath>

namespace vibe::home_mountains {
namespace {
constexpr float kPlain = 30.0f;      // the low country's usual height (m)
float ease(float a, float b, float x) { const float t = std::clamp((x - a) / (b - a), 0.0f, 1.0f); return t * t * (3.0f - 2.0f * t); }
}
Point at(double hx, double hz) {
    Point p;
    if (const float R = range::height(hx, hz); R > 0.0f) {
        p.height = R;
        // (the hills of the landscape lie on it and reach the snow line earlier: a lower, softer edge)
        p.snow = ease(70.0f, 165.0f, range::climate(kPlain + R, hx, hz));
    }
    if (const volcano::Sample v = volcano::sample(float(hx), float(hz), false); v.weight > 0.0f) {
        const float h = std::max((v.height - kPlain) * v.weight, 0.0f);
        if (h > p.height) { p.height = h; p.snow = 0.42f * ease(90.0f, 260.0f, v.height) + 0.5f * ease(330.0f, 560.0f, v.height); }
    }
    return p;
}
std::vector<uint8_t> picture() {
    std::vector<Point> g(size_t(width) * depth);
    for (int j = 0; j < depth; ++j)
        for (int i = 0; i < width; ++i) g[size_t(j) * width + i] = at(double(west) + (j + 0.5) * cell, double(north) + (i + 0.5) * cell);
    std::vector<uint8_t> out(g.size() * 4);
    auto H = [&](int i, int j) { return g[size_t(std::clamp(j, 0, depth - 1)) * width + std::clamp(i, 0, width - 1)].height; };
    auto byte = [](float v) { return uint8_t(std::clamp(v, 0.0f, 1.0f) * 255.0f + 0.5f); };
    for (int j = 0; j < depth; ++j)
        for (int i = 0; i < width; ++i) {
            uint8_t* o = &out[(size_t(j) * width + i) * 4];
            const Point& p = g[size_t(j) * width + i];
            o[0] = byte(p.height / top); o[1] = byte(p.snow);
            o[2] = byte(0.5f + (H(i + 1, j) - H(i - 1, j)) / (4.0f * cell * steepest));
            o[3] = byte(0.5f + (H(i, j + 1) - H(i, j - 1)) / (4.0f * cell * steepest));
        }
    return out;
}
}  // namespace vibe::home_mountains
