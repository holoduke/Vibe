#pragma once
// The patch terrain's quadtree nodes: their key, their lowest / highest ground, and the rules that keep
// sampling that ground off the frame thread (2026-12-05, "stall2"; docs/ARCHITECTURE.md "Video memory and
// RAM, and loading stalls"). Pure logic: vk_engine/terrain/terrain_patches.cpp uses it, tests/test_stream_budget.cpp
// tests it.
//
// A node's box was 5 x 5 samples of the CPU's ground, made on the frame thread the first time the node was
// looked at. Away from home that is the 9-octave world formula: a few hundred new nodes a frame in fast
// travel (and every node at once after a chart change) were the 20 - 130 ms `+terrain-patches` frames. Now:
//   * a node never seen is given its PARENT's box (the parent's samples plus its larger margin hold the
//     child's ground: a box that is too big only keeps a patch that could have been culled or splits a node
//     a little early - never a hole);
//   * its key is queued, and a worker samples the queue (jobs::run_long); the frame takes the results;
//   * the queue is also fed AHEAD of the camera: the same tree is walked from where the camera will be in
//     `kLeadS` seconds (no view test), so in steady travel the boxes are there before they are looked at.
//   * the top level (2 km nodes, at most a few dozen) is always sampled at once: it has no parent.
#include <glm/vec2.hpp>
#include <glm/vec3.hpp>
#include <glm/geometric.hpp>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <unordered_map>
#include <vector>

namespace tpnodes {

// N interior quads plus a skirt all around. Six columns keep two adjacent
// rows of a strip within 14 vertices, reusing expensive height evaluations.
// A tile's indices still use the full row stride. Adding its base vertex
// selects a subrectangle of the original grid, including the outer skirt.
template<uint32_t N, uint32_t divisions = 1>
std::vector<uint16_t> grid_indices() {
    static_assert(N > 0 && N <= 253);
    static_assert(divisions > 0 && (N + 2) % divisions == 0);
    constexpr uint32_t row = N + 3, width = 6, side = (N + 2) / divisions;
    std::vector<uint16_t> out;
    out.reserve(side * side * 6);
    for (uint32_t x = 0; x < side; x += width)
        for (uint32_t j = 0; j < side; ++j)
            for (uint32_t i = x; i < std::min(x + width, side); ++i) {
                const auto a = uint16_t(j * row + i), b = uint16_t(a + 1);
                const auto c = uint16_t(a + row), d = uint16_t(c + 1);
                out.insert(out.end(), { a, c, b, b, c, d });
            }
    return out;
}

struct Bounds { float lo, hi, residual; };

// Approximate the screen error of linear interpolation. The measured
// midpoint residual spans half a node. Quadratic height error falls with
// the square of the spacing. Keep a floor for detail missed by 5x5 probes
// and a ceiling so an isolated cliff cannot take the whole patch budget.
inline bool refine(float distance, float side, float split, float residual,
                   float focal_px, int quads, bool previously_split) {
    if (residual < 0.f) return distance < side * split; // borrowed bounds
    const float step = 2.f / float(quads);
    const float error_distance = residual * step * step * focal_px / 0.65f;
    const float threshold = std::clamp(error_distance, side*split*.80f, side*split*1.35f);
    return distance < threshold * (previously_split ? 1.10f : 1.f);
}

// terrain_patch.vert uses height above the ground under the camera for
// its skirt, even when the camera is level with a distant mountainside.
inline float skirt_depth(float x, float z, float side, float camera_height) {
    const float dx = std::max(std::abs(x), std::abs(x + side));
    const float dz = std::max(std::abs(z), std::abs(z + side));
    const float t = std::sqrt(dx * dx + dz * dz + camera_height * camera_height);
    return 30.f * std::min(t / 2048.f, 1.f) + 0.40f;      // (5 cm; 40 in snow, where a trench may cross from one patch into a coarser one)
}

inline uint64_t key(int level, int ix, int iz) {
    return (uint64_t(uint32_t(level)) << 56) ^ (uint64_t(uint32_t(ix) & 0xFFFFFFFu) << 28) ^ uint64_t(uint32_t(iz) & 0xFFFFFFFu);
}

// The margin a node's box gets over its samples: the CPU's ground is not the drawn one to the centimetre and
// the samples miss what lies between them.
inline float margin(float size) { return 2.5f + 0.2f * size; }

// 5 x 5 samples of `ground(x, z)` over the node (ix, iz) of side `size`, with the margin.
template <class G>
Bounds sample(const G& ground, int ix, int iz, float size, bool adaptive = false) {
    float probe[5][5];
    float lo = 1e30f, hi = -1e30f;
    for (int j = 0; j <= 4; ++j)
        for (int i = 0; i <= 4; ++i) {
            const float h = ground((float(ix) + 0.25f * float(i)) * size, (float(iz) + 0.25f * float(j)) * size);
            lo = std::min(lo, h); hi = std::max(hi, h);
            if (adaptive) probe[j][i] = h;
        }
    const float m = margin(size);
    float error = -1.f;
    if (adaptive) {
        // Test both diagonals as well as the axes. A saddle can have
        // zero axial curvature and still need more triangles.
        for (int y=1; y<4; ++y) for (int x=1; x<4; ++x) {
            const auto check = [&](int dx, int dy) {
                const float linear = (probe[y-dy][x-dx] + probe[y+dy][x+dx])*.5f;
                error = std::max(error, std::abs(probe[y][x]-linear));
            };
            check(1,0); check(0,1); check(1,1); check(1,-1);
        }
    }
    return { lo - m, hi + m, error };
}

// Where to walk the tree ahead from: the camera `lead_s` seconds on at its ground speed, at most `max_m` away.
// Standing (under 3 m/s) there is no lead: the point is the eye.
inline glm::vec3 lead_point(const glm::vec3& eye, const glm::vec3& vel, float lead_s, float max_m) {
    const glm::vec3 v(vel.x, 0.0f, vel.z);
    const float s = glm::length(v);
    if (!(s > 3.0f)) return eye;
    const float d = std::min(s * lead_s, max_m);
    return eye + v * (d / s);
}

// THE HEIGHTS OF A PATCH ARE KEPT (2026-12-29; shaders/terrain_patch_heights.comp works them out): the place each patch
// has in the buffer, and which patches are due this frame. The formula's detail goes by the distance from the eye and the ground
// near by changes underfoot, so nothing is kept for good: the nearest patches are worked out every frame, those from
// about 25 m on every second, from 50 m every fourth, from 100 m every eighth - each in its own turn, not all at once.
class HeightCache {
public:
    static constexpr uint32_t kPlaces = 512;                // (patches a frame: 140 to 250 as a rule)
    static constexpr uint32_t kHeights = 65 * 65;           // a patch
    struct Place { uint32_t at; bool due; };
    static constexpr uint32_t period(int level) { return level <= 0 ? 1u : level == 1 ? 2u : level == 2 ? 4u : 8u; }
    void clear() { index_.clear(); places_.assign(kPlaces, {}); hand_ = 0; }
    // A patch drawn this frame (each once, at most kPlaces a frame). `fresh`: worked out whatever its age.
    Place place(uint64_t node, int level, uint32_t frame, bool fresh) {
        if (places_.empty()) clear();
        auto [it, added] = index_.try_emplace(node, 0u);
        if (added) {
            // The next place no patch used last frame either; when there is none, one not yet used in this frame.
            for (uint32_t n = 0; n < 2 * kPlaces; ++n, hand_ = (hand_ + 1) % kPlaces)
                if (!places_[hand_].taken || frame - places_[hand_].used >= (n < kPlaces ? 2u : 1u)) break;
            if (places_[hand_].taken) index_.erase(places_[hand_].node);
            places_[hand_] = { node, frame, frame, true };
            it->second = hand_;
            hand_ = (hand_ + 1) % kPlaces;
            return { it->second, true };
        }
        auto& p = places_[it->second];
        p.used = frame;
        const uint32_t every = period(level);
        const bool due = fresh || frame - p.made >= every || ((frame + it->second) & (every - 1)) == 0;
        if (due) p.made = frame;
        return { it->second, due };
    }
private:
    struct Slot { uint64_t node = 0; uint32_t used = 0, made = 0; bool taken = false; };
    std::unordered_map<uint64_t, uint32_t> index_;
    std::vector<Slot> places_;
    uint32_t hand_ = 0;
};

constexpr float kLeadS    = 2.0f;     // seconds ahead the boxes are asked for
constexpr float kLeadMax  = 700.0f;   // m: at most this far (half the patches' reach)
constexpr int   kJobMax   = 512;      // nodes a worker job samples (it is started again while some are asked)

}  // namespace tpnodes
