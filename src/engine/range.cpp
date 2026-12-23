#include "engine/range.h"
#include "engine/resource.h"
#define MINIZ_NO_ZLIB_COMPATIBLE_NAMES
#include <miniz.h>
#include <cmath>

namespace vibe::range {
const std::vector<uint16_t>& field() {
    static const std::vector<uint16_t> data = [] {
        std::vector<uint16_t> d(size_t(width) * size_t(depth));
        const auto src = res::read("asset:world/range.vgeo");
        if (!src.ok || tinfl_decompress_mem_to_mem(d.data(), d.size() * 2, src.bytes.data(), src.bytes.size(), 0) != d.size() * 2) d.clear();
        return d;
    }();
    return data;
}
float lookup(double hx, double hz) {
    const auto& d = field();
    if (d.empty()) return 0.0f;
    const double u = (hz - double(north)) / cell - 0.5, v = (double(east) - hx) / cell - 0.5;
    const int i = int(std::floor(u)), j = int(std::floor(v));
    if (i < 1 || j < 1 || i > width - 3 || j > depth - 3) return 0.0f;
    const auto weights = [](float f, float w[4]) {
        const float g = 1.0f - f;
        w[0] = g * g * g / 6.0f; w[3] = f * f * f / 6.0f;
        w[1] = (4.0f - 6.0f * f * f + 3.0f * f * f * f) / 6.0f; w[2] = 1.0f - w[0] - w[1] - w[3];
    };
    float wx[4], wy[4];
    weights(float(u - i), wx); weights(float(v - j), wy);
    float h = 0.0f;
    for (int y = 0; y < 4; ++y) {
        const uint16_t* r = d.data() + size_t(j - 1 + y) * size_t(width) + size_t(i - 1);
        h += wy[y] * (wx[0] * r[0] + wx[1] * r[1] + wx[2] * r[2] + wx[3] * r[3]);
    }
    return h / 64.0f;
}
} // namespace vibe::range
