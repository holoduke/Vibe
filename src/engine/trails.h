#pragma once
// THE WALKING TRAILS (2026-12-24; docs/systems/terrain.md "Walking trails"). levels/city/world/home.trails says where they go,
// tools/trails/make_trails.py finds the way over the land, wears it with feet and washes it with rain, and writes
// levels/city/world/home.trailnet - the very words the shaders read (shaders/trails.glsl; listed in the script). Here: the file,
// checked, and the one question the CPU asks (is a tree, a rock or a prop in the way). Home coordinates.
// No engine types: tests/test_trails.cpp.
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <sstream>
#include <string>
#include <utility>
#include <vector>

namespace vibe::trails {

inline constexpr const char* kFile = "assets/world/home.trailnet";
inline constexpr uint32_t kMagic = 0x314c5254u;      // 'TRL1'
inline constexpr float kHalf = 0.7f;                 // half a tread with its trodden edge (m)
inline constexpr float kTree = 3.0f;                 // a tree's trunk keeps this far off, so that its low boughs leave the way free

struct Net {
    std::vector<uint32_t> w;                         // empty: no trails
    float f(size_t i) const { float v; std::memcpy(&v, &w[i], 4); return v; }

    // The file's bytes: false (and no trails) when anything in it points outside it.
    bool load(const std::vector<uint8_t>& b) {
        w.clear();
        if (b.size() < 64 || b.size() % 4) return false;
        std::vector<uint32_t> v(b.size() / 4);
        std::memcpy(v.data(), b.data(), b.size());
        const uint64_t n = v.size(), cells = uint64_t(v[1]) * v[2];
        if (v[0] != kMagic || v[15] != n || v[7] != 16 || v[8] != 16 + cells || v[9] < v[8] || v[10] != uint64_t(v[9]) + 8ull * v[3] ||
            uint64_t(v[10]) + uint64_t(v[11]) * v[14] != n) return false;
        for (uint64_t c = 0; c < cells; ++c) if ((v[16 + c] >> 8) + (v[16 + c] & 255u) > v[9] - v[8]) return false;
        for (uint64_t i = v[8]; i < v[9]; ++i) if (v[i] >= v[3]) return false;
        w = std::move(v);
        return f(6) > 0.0f ? true : (w.clear(), false);
    }
    // Is a trail's middle within r metres?
    bool within(float x, float z, float r) const {
        if (w.empty() || !(std::abs(x) < 1e6f && std::abs(z) < 1e6f)) return false;
        const float c = f(6), e = r + 1.0f;                 // (a cell lists the stretches 4 m round it: its neighbours answer for more)
        const int x0 = std::max(int(std::floor((x - e - f(4)) / c)), 0), x1 = std::min(int(std::floor((x + e - f(4)) / c)), int(w[1]) - 1);
        const int z0 = std::max(int(std::floor((z - e - f(5)) / c)), 0), z1 = std::min(int(std::floor((z + e - f(5)) / c)), int(w[2]) - 1);
        for (int j = z0; j <= z1; ++j)
            for (int i = x0; i <= x1; ++i) {
                const uint32_t cw = w[16 + size_t(j) * w[1] + size_t(i)];
                for (uint32_t k = 0; k < (cw & 255u); ++k) {
                    const size_t s = w[9] + 8u * size_t(w[w[8] + (cw >> 8) + k]);
                    const float vx = f(s + 2) - f(s), vz = f(s + 3) - f(s + 1), ox = x - f(s), oz = z - f(s + 1);
                    const float t = std::clamp((ox * vx + oz * vz) / std::max(vx * vx + vz * vz, 1e-6f), 0.0f, 1.0f);
                    if (std::hypot(ox - vx * t, oz - vz * t) < r) return true;
                }
            }
        return false;
    }
};

// The trails as lines of points, home coordinates, for whoever walks them (npc.h set_trails). A trail's stretches follow each other
// in the file; a break in the line begins a new one.
inline std::vector<std::vector<std::pair<float, float>>> lines(const Net& n) {
    std::vector<std::vector<std::pair<float, float>>> out;
    if (n.w.empty()) return out;
    uint32_t last = ~0u;
    for (uint32_t i = 0; i < n.w[3]; ++i) {
        const size_t s = n.w[9] + 8u * size_t(i);
        const std::pair<float, float> a{ n.f(s), n.f(s + 1) }, b{ n.f(s + 2), n.f(s + 3) };
        if (n.w[s + 6] != last || out.empty() || std::hypot(out.back().back().first - a.first, out.back().back().second - a.second) > 0.05f) out.push_back({ a });
        last = n.w[s + 6];
        out.back().push_back(b);
    }
    return out;
}

// WHERE A TRAIL GOES OVER A BROOK (2026-12-26): a plank bridge's floor or a row of stepping stones, a line from bank to bank. The boards
// and stones are solid objects (places/trail_things.cpp); those who walk by the ground's height (npc.h set_ground) ask here.
struct Over { float ax = 0, az = 0, bx = 0, bz = 0, half = 0, y = 0; };
// The `over` lines of home.trailthings.
inline std::vector<Over> overs(const std::string& text) {
    std::vector<Over> out;
    std::istringstream in(text);
    for (std::string l; std::getline(in, l);) {
        std::istringstream is(l);
        std::string k; Over o;
        if (is >> k && k == "over" && is >> o.ax >> o.az >> o.bx >> o.bz >> o.half >> o.y) out.push_back(o);
    }
    return out;
}
// The floor's height at x z; false: none there.
inline bool over_at(const std::vector<Over>& all, float x, float z, float& y) {
    for (const Over& o : all) {
        const float vx = o.bx - o.ax, vz = o.bz - o.az, L2 = vx * vx + vz * vz, px = x - o.ax, pz = z - o.az, t = px * vx + pz * vz;
        if (t < 0.0f || t > L2) continue;
        const float d = px * vz - pz * vx;
        if (d * d > o.half * o.half * L2) continue;
        y = o.y;
        return true;
    }
    return false;
}
const std::vector<Over>& home_overs();      // home's, read once (trails.cpp)

// Home's trails, read once (trails.cpp). VIBE_NO_TRAILS=1: none. `w` ends where the strips begin: only the shaders read those.
const Net& home();
// The file's words, all of them, for the shaders' buffer (trails_gpu.cpp): given away, so that no copy stays in memory.
std::vector<uint32_t> take_words();

}  // namespace vibe::trails
