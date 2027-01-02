#pragma once
// THE LIE OF THE LAND (2027-01-02): is a spot in a hollow or out on a crest? One number, +1 .. -1, from the land's heights every
// 16 m: how far the ground lies under (+) or over (-) the mean of its surroundings, near by (~30 m: a gully, a knoll) and
// wider (~90 m: a valley's floor, a ridge). Water and soil gather in the hollows, wind and sun dry the crests: what grows, how dense
// and how high, and the colour of the ground go by it. Before, all that went by height, slope and noise alone: a gully and the crest beside
// it were the same wood and the same turf.
// The card's copy: terrain/land_map.cpp -> shaders/land_map.glsl land_lie(). The streamed cells work their own out on the same lattice
// (nature/veg_stream.cpp), so a tree stands by the same number whenever it is asked for. Tests: tests/test_land_lie.cpp `[landlie]`.
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <memory>
#include <vector>

namespace vibe::land_lie {

constexpr float kStep  = 16.0f;      // metres between two heights (the same lattice everywhere: whole multiples of it)
constexpr int   kReach = 8;          // nodes a point's number looks out to (2 near, then 6 round those)
constexpr float kNear[3] = { 0.375f, 0.25f, 0.0625f };                                                   // 1 4 6 4 1
constexpr float kWide[7] = { 0.1581f, 0.1467f, 0.1172f, 0.0806f, 0.0477f, 0.0243f, 0.0045f };            // a bell of 2.55 nodes, cut at 6
constexpr float kHalfNear = 1.6f, kHalfWide = 4.5f;      // metres under the mean at which each says "half"

inline float soft(float v, float half) { return v / (std::fabs(v) + half); }
// near: the mean round about less the ground's own height; wide: the mean further out less the near one.
inline float number(float near_d, float wide_d) { return std::clamp(0.62f * soft(near_d, kHalfNear) + 0.62f * soft(wide_d, kHalfWide), -1.0f, 1.0f); }

// The numbers of nx x nz heights (row by row). Under `sea` the ground counts as the water's level: a beach is no crest. The outer
// kReach nodes lean on the grid's edge and are not to be used.
inline void make(const float* h, int nx, int nz, float sea, std::vector<float>& out) {
    const size_t n = size_t(nx) * size_t(nz);
    std::vector<float> g(n), a(n), m(n);
    for (size_t i = 0; i < n; ++i) g[i] = std::max(h[i], sea);
    const auto blur = [&](const std::vector<float>& src, std::vector<float>& dst, const float* k, int r) {
        for (int j = 0; j < nz; ++j) {
            const float* s = &src[size_t(j) * size_t(nx)];
            float* d = &a[size_t(j) * size_t(nx)];
            for (int i = 0; i < nx; ++i) {
                float v = k[0] * s[i];
                for (int q = 1; q <= r; ++q) v += k[q] * (s[std::max(i - q, 0)] + s[std::min(i + q, nx - 1)]);
                d[i] = v;
            }
        }
        for (int j = 0; j < nz; ++j) {
            float* d = &dst[size_t(j) * size_t(nx)];
            const float* s = &a[size_t(j) * size_t(nx)];
            for (int i = 0; i < nx; ++i) d[i] = k[0] * s[i];
            for (int q = 1; q <= r; ++q) {
                const float* u = &a[size_t(std::max(j - q, 0)) * size_t(nx)];
                const float* v = &a[size_t(std::min(j + q, nz - 1)) * size_t(nx)];
                for (int i = 0; i < nx; ++i) d[i] += k[q] * (u[i] + v[i]);
            }
        }
    };
    blur(g, m, kNear, 2);
    out.resize(n);
    std::vector<float> w(n);
    blur(m, w, kWide, 6);
    for (size_t i = 0; i < n; ++i) out[i] = number(m[i] - g[i], w[i] - m[i]);
}

// Between four nodes; fx, fz in nodes.
inline float between(const float* v, int nx, int nz, float fx, float fz) {
    fx = std::clamp(fx, 0.0f, float(nx - 1) - 0.001f); fz = std::clamp(fz, 0.0f, float(nz - 1) - 0.001f);
    const int i = int(fx), j = int(fz);
    const float tx = fx - float(i), tz = fz - float(j);
    const float* r = v + size_t(j) * size_t(nx) + size_t(i);
    return (r[0] * (1.0f - tx) + r[1] * tx) * (1.0f - tz) + (r[nx] * (1.0f - tx) + r[nx + 1] * tx) * tz;
}

// WHAT GROWS HERE GROWS AS IF LOWER DOWN OR HIGHER UP: by so many metres less. A gully high in the hills is sheltered and wet, trees climb
// in it past the woods' upper end; on a knoll they stop sooner. `above`: metres over the water. (shaders/land_map.glsl lie_lift: the same)
inline float lift(float above, float lie) { return lie > 0.0f ? std::min(0.5f * std::max(above - 6.0f, 0.0f), 18.0f) * lie : 16.0f * lie; }
// The closed woods thin out on a crest: rock near the surface, wind. (land_map.glsl lie_woods)
inline float woods(float lie) {
    const float t = std::clamp((-lie - 0.30f) / 0.50f, 0.0f, 1.0f);
    return 1.0f - 0.38f * t * t * (3.0f - 2.0f * t);
}

// The card's picture as it is kept in memory, for whoever works out of the frame's thread (terrain/land_map.cpp). The same numbers as
// make() gives for the same lattice, so it does not matter which of the two a cell had.
struct Map {
    float x0 = 0.0f, z0 = 0.0f;      // the chart place of node (0, 0)
    int   n = 0;
    uint32_t serial = 0;             // globe::chart_serial() it was made in
    std::vector<float> h, lie;
    bool covers(float ax, float az, float bx, float bz) const {
        const float in = float(kReach) * kStep, side = float(n - 1) * kStep;
        return n > 2 * kReach && ax >= x0 + in && az >= z0 + in && bx <= x0 + side - in && bz <= z0 + side - in;
    }
    float at(float x, float z) const { return between(lie.data(), n, n, (x - x0) / kStep, (z - z0) / kStep); }
};
std::shared_ptr<const Map> round_eye();      // null before the first is made

}  // namespace vibe::land_lie
