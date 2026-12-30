#pragma once
// WHERE A STREAM'S WATER CAN STAND ROUND THE EYE: 32 x 32 cells of 8 m, each with the highest its surface can be in it and the few
// segments of the course that can hold a wet place there. The search for the surface (shaders/water_relief.glsl
// wr_stream_surface) asks this first: dry ground is known to be dry without looking the course up, and a wet place looks at
// a handful of segments in place of the 24 and more whose boxes hold it. It only ever says "perhaps": what it leaves out
// cannot matter, so the answer is the same to the last bit (tests/test_stream_near.cpp). Shader twin: water_course.glsl
// wc_near_cell - KEEP IN STEP.
#include "engine/water_course.h"
#include <algorithm>
#include <cmath>
#include <cstdint>

namespace vibe::stream_near {

constexpr int   kSide = 32;
constexpr float kCell = 8.0f;
constexpr float kTopStep = 32.0f;                          // steps of height a metre (15 bits: to 1023 m)
constexpr float kPastBrook = 4.0f, kPastRiver = 14.0f;     // m past the reach key at which a brook's / a river's water has surely ended (water_course.glsl kWcPast*)
constexpr float kBlend = 1.6f;                             // ... and how much further a segment can still have a say (the seam's blend)
constexpr float kOther = 25.0f;                            // ... and another course beside a river (its valley's level)
constexpr float kRise = 1.1f;                              // m the relief and a boat's wave can lift it (wr_relief 0.5, WS_WAKE_UP 0.55)

// domain: the corner's x and z, 1 / cell, 1 = in use. A cell: height (15 bits) | segments (4, 0 = ask everywhere) | first (10) | course (3); 0 = dry.
struct Cells {
    glm::vec4  domain;
    glm::uvec4 cells[kSide * kSide / 4];
};
static_assert(sizeof(Cells) == 257 * 16);

inline glm::vec2 corner(glm::vec2 eye) { return (glm::floor(eye / kCell) - float(kSide / 2)) * kCell; }

// From a segment to a box, squared.
inline float box_d2(glm::vec2 a, glm::vec2 b, glm::vec2 lo, glm::vec2 hi) {
    auto to_box = [&](glm::vec2 p) { const glm::vec2 d = p - glm::clamp(p, lo, hi); return glm::dot(d, d); };
    const glm::vec2 ab = b - a;
    const float l2 = std::max(glm::dot(ab, ab), 1e-6f);
    auto to_seg = [&](glm::vec2 p) { const glm::vec2 d = p - (a + ab * std::clamp(glm::dot(p - a, ab) / l2, 0.0f, 1.0f)); return glm::dot(d, d); };
    float t0 = 0.0f, t1 = 1.0f;                            // (through it?)
    for (int i = 0; i < 2; ++i) {
        if (std::abs(ab[i]) < 1e-6f) { if (a[i] < lo[i] || a[i] > hi[i]) t1 = -1.0f; continue; }
        const float u = (lo[i] - a[i]) / ab[i], v = (hi[i] - a[i]) / ab[i];
        t0 = std::max(t0, std::min(u, v)); t1 = std::min(t1, std::max(u, v));
    }
    if (t0 <= t1) return 0.0f;
    return std::min({ to_box(a), to_box(b), to_seg(lo), to_seg(hi), to_seg({ lo.x, hi.y }), to_seg({ hi.x, lo.y }) });
}

inline void build(Cells& out, const wc::Course& st, glm::vec2 eye) {
    struct Cell { int first = 1 << 20, last = -1, course = -1; float top = -1e9f; uint32_t courses = 0; bool wet = false, whole = false; };
    static thread_local Cell g[kSide * kSide];
    std::fill_n(g, kSide * kSide, Cell{});
    const glm::vec2 o = corner(eye);
    out.domain = glm::vec4(o, 1.0f / kCell, 1.0f);
    const int nc = std::min(int(st.runs.size()), wc::kMaxCourses);
    for (int c = 0; c < nc; ++c) {
        const wc::Run& R = st.runs[size_t(c)];
        const float past = R.big() ? kPastRiver : kPastBrook, inv_n = 1.0f / float(std::max(R.last - R.first, 1));
        for (int k = R.first; k < R.last; ++k) {
            const glm::vec4 &A = st.pts[size_t(k)], &B = st.pts[size_t(k) + 1];
            const float hw = std::max(std::abs(A.w), std::abs(B.w));
            const float depth = std::max(glm::mix(R.depth0, R.depth1, float(k - R.first) * inv_n), glm::mix(R.depth0, R.depth1, float(k + 1 - R.first) * inv_n));
            const float ra = hw + 1.18f * depth + 0.35f;
            const bool  odd = 1.5f + 0.25f * hw + (R.big() ? 2.9f : 0.0f) > past - 0.5f;      // (wider than the measure above holds for: no list)
            const float about = ra + past + kOther;
            const glm::ivec2 lo(glm::clamp(glm::floor((glm::min(glm::vec2(A), glm::vec2(B)) - about - o) / kCell), 0.0f, float(kSide)));
            const glm::ivec2 hi(glm::clamp(glm::floor((glm::max(glm::vec2(A), glm::vec2(B)) + about - o) / kCell), -1.0f, float(kSide - 1)));
            for (int y = lo.y; y <= hi.y; ++y)
                for (int x = lo.x; x <= hi.x; ++x) {
                    Cell& e = g[y * kSide + x];
                    const glm::vec2 q = o + glm::vec2(x, y) * kCell;
                    const float key = std::sqrt(box_d2(glm::vec2(A), glm::vec2(B), q - 0.01f, q + kCell + 0.01f)) - ra;
                    if (key <= past + kOther) e.courses |= 1u << c;
                    if (key > past + kBlend) continue;      // (dry of this one)
                    if (e.course >= 0 && e.course != c) e.whole = true;
                    if (key <= past) e.wet = true;
                    if (odd) { e.whole = true; e.wet = true; }
                    e.course = c;
                    e.first = std::min(e.first, k); e.last = std::max(e.last, k);
                    e.top = std::max({ e.top, A.z, B.z });
                }
        }
    }
    for (int i = 0; i < kSide * kSide; ++i) {
        const Cell& e = g[i];
        uint32_t v = 0;
        if (e.wet) {
            const int n = e.last - e.first + 1;
            const bool beside = st.runs[size_t(e.course)].big() && (e.courses & ~(1u << e.course)) != 0u;      // (two valleys side by side: the river asks for both)
            const bool list = !e.whole && !beside && n <= 15 && e.first < 1024;
            v = uint32_t(std::clamp(std::ceil((e.top + kRise) * kTopStep) + 1.0f, 1.0f, 32767.0f)) << 17;
            if (list) v |= uint32_t(n) << 13 | uint32_t(e.first) << 3 | uint32_t(e.course);
        }
        out.cells[i >> 2][i & 3] = v;
    }
}

} // namespace vibe::stream_near
