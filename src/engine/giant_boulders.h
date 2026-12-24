#pragma once
// GIANT BOULDERS (2026-12-24, the owner: "larger boulders as well, specially down the slope of the volcano, a few
// really big ones ... realistically placed, maybe some are broken even").
//
// WHERE one lies is where it would have come to rest: it breaks loose high up and runs down the real ground, gaining by
// the height it loses and losing by a share of the way (its own: a slab slides short, a round block runs far), and stops
// when nothing is left. So they lie in the hollows, on the benches and at the foot, thin on the steep faces between.
// The list is a pure function of the ground - the same on every PC. The pieces: tools/rocks/make_formations.py
// --set giants (assets/rocks/giants.rockf); they are stood up in rock_formations.cpp place_giants.
#include <glm/glm.hpp>
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <vector>

namespace vibe::giants {

enum Kind { Whole, Tall, Slab, Split, Fallen, Burst, KindCount };
inline const char* name(int k) {
    static const char* n[KindCount] = { "giant_whole", "giant_tall", "giant_slab", "giant_split", "giant_fallen", "giant_burst" };
    return n[k];
}
// A piece of several blocks lies along the slope, its front downhill; a single block as it stopped.
inline bool spread(int k) { return k == Slab || k == Fallen || k == Burst; }
// How far a piece reaches from its middle at size 1, metres.
inline float reach(int k) { return k == Whole || k == Tall ? 4.2f : k == Split ? 6.5f : k == Slab ? 6.8f : 8.5f; }

struct Boulder { glm::vec2 at{0.f}; float size = 1.f, yaw = 0.f, tilt = 0.f; int kind = Whole; };

struct Rng {
    uint32_t s;
    explicit Rng(uint32_t seed) : s(seed * 2654435761u | 1u) { (*this)(); (*this)(); }
    float operator()() { s ^= s << 13; s ^= s >> 17; s ^= s << 5; return float(s >> 8) / 16777216.f; }
    float in(float a, float b) { return a + (b - a) * (*this)(); }
};

// The slope (rise per metre) over a boulder's own footing, pointing downhill.
template <class Ground> glm::vec2 fall_line(const Ground& g, glm::vec2 p, float r) {
    return glm::vec2(g(p.x - r, p.y) - g(p.x + r, p.y), g(p.x, p.y - r) - g(p.x, p.y + r)) / (2.f * r);
}

// Runs a block down from `p`; false when it is still going after 2.4 km. `drag`: height lost per metre of way.
template <class Ground> bool run_down(const Ground& g, glm::vec2& p, float drag, float footing) {
    constexpr float kStep = 7.f;
    float left = 5.f, h = g(p.x, p.y);
    glm::vec2 dir(0.f);
    for (int k = 0; k < 340; ++k) {
        const glm::vec2 f = fall_line(g, p, footing);
        dir = dir * std::min(left / 40.f, .8f) + f;           // (the faster it goes the less it turns)
        const float l = glm::length(dir);
        if (l < 1e-4f) return true;
        dir /= l;
        const glm::vec2 q = p + dir * kStep;
        const float hq = g(q.x, q.y);
        left = std::min(left + (h - hq) - drag * kStep, 70.f);
        if (left <= 0.f) return true;
        p = q; h = hq;
    }
    return false;
}

struct Rule {
    int huge = 0, large = 0, big = 0;      // how many: 15 - 22 m, 8 - 14 m, 4 - 7 m across
    uint32_t seed = 1;
    int fall = 0;                          // up to so many more came off the same face, each at its own time: a trail down to the foot
    int tries = 24;                        // places asked for one block (more where few places are steep)
    float split = 0.f;                     // 0..1: how many of the whole ones broke after all
};
// A break is fresh (pale and clean) or as old and grown over as the rest: about even.
inline bool fresh(const Boulder& b) { return (b.kind == Split || b.kind == Fallen) && Rng(uint32_t(int(b.at.x * 7.f)) * 73856093u ^ uint32_t(int(b.at.y * 7.f)) * 19349663u)() < .5f; }

// `start(rng, p)`: a place where a block may break loose (false: not there). `free(p, r)`: may one of radius r lie there.
template <class Ground, class Start, class Free>
std::vector<Boulder> place(const Rule& R, const Ground& g, const Start& start, const Free& free) {
    std::vector<Boulder> out;
    const auto fits = [&](const Boulder& b, float room) {
        const float r = b.size * reach(b.kind);
        for (const Boulder& o : out) if (glm::distance(o.at, b.at) < room * (r + o.size * reach(o.kind))) return false;
        return free(b.at, r);
    };
    // (its turn, and whether the ground under it is even enough to lie on)
    const auto settle = [&](Boulder& b, Rng& r) {
        const float R0 = b.size * reach(b.kind) * .7f;
        const glm::vec2 f = fall_line(g, b.at, std::max(R0, 2.f));
        const float s = glm::length(f);
        if (s > .75f) return false;                           // (nothing this size stays on a face like that)
        b.yaw = r.in(-3.14f, 3.14f);
        if (!spread(b.kind)) return true;
        const glm::vec2 d = s > .05f ? f / s : glm::vec2(std::sin(b.yaw), std::cos(b.yaw));
        b.yaw = std::atan2(d.x, d.y);
        b.tilt = std::atan(s);
        const float h = g(b.at.x, b.at.y);
        for (int k = 0; k < 6; ++k) {
            const glm::vec2 o = glm::vec2(std::cos(1.047f * float(k)), std::sin(1.047f * float(k))) * R0;
            if (std::abs(g(b.at.x + o.x, b.at.y + o.y) - (h - glm::dot(f, o))) > .8f * b.size) return false;
        }
        return true;
    };
    const int total = R.huge + R.large + R.big;
    for (int n = 0; n < total; ++n) {
        const bool huge = n < R.huge, large = !huge && n < R.huge + R.large;
        for (int t = 0; t < (huge ? std::max(160, R.tries) : R.tries); ++t) {
            Rng r(R.seed + uint32_t(n) * 977u + uint32_t(t) * 131071u);
            Boulder b;
            b.size = huge ? r.in(1.9f, 2.7f) : large ? r.in(1.05f, 1.7f) : r.in(.5f, .95f);
            const float u = Rng(R.seed + uint32_t(n) * 7919u)();      // (its kind is settled before its place: else the kinds that lie anywhere win)
            // (what fell far and is large broke more often than not)
            b.kind = huge ? (u < .25f ? Whole : u < .40f ? Tall : u < .68f ? Split : u < .88f ? Fallen : Burst)
                          : (u < .36f ? Whole : u < .54f ? Tall : u < .68f ? Slab : u < .82f ? Split : u < .91f ? Fallen : Burst);
            if (R.split > 0.f && b.kind <= Tall && r() < R.split) b.kind = r() < .6f ? Split : Fallen;
            if (!start(r, b.at)) continue;
            const glm::vec2 face = b.at;
            const float drag = b.kind == Slab ? r.in(.42f, .72f) : r.in(.24f, .60f);
            if (!run_down(g, b.at, drag, std::max(2.5f * b.size, 3.f))) continue;
            if (!settle(b, r) || !fits(b, huge ? 1.6f : 1.05f)) continue;
            const Boulder parent = b;
            out.push_back(b);
            // what came off a large one on the way: a few smaller ones near it, more of them below than above
            if (huge || large)
                for (int k = 0, m = int(r.in(0.f, huge ? 5.f : 3.f)); k < m; ++k) {
                    Boulder c;
                    c.size = parent.size * r.in(.18f, .38f);
                    c.kind = r() < .6f ? Whole : Tall;
                    const glm::vec2 f = fall_line(g, parent.at, 6.f);
                    const float a = std::atan2(f.y, f.x) + r.in(-1.5f, 1.5f), d = parent.size * reach(parent.kind) * r.in(1.15f, 2.4f);
                    c.at = parent.at + d * glm::vec2(std::cos(a), std::sin(a));
                    if (settle(c, r) && fits(c, .95f)) out.push_back(c);
                }
            for (int k = 0; k < R.fall; ++k) {
                Boulder c;
                const float v = r();
                c.size = r.in(.32f, .60f) + .75f * v * v * v;             // (many of a few metres, now and then a large one)
                const float w = r();
                c.kind = w < .34f ? Whole : w < .52f ? Tall : w < .66f ? Slab : w < .86f ? Split : Fallen;
                c.at = face + glm::vec2(r.in(-34.f, 34.f), r.in(-34.f, 34.f));
                const float d = r.in(.22f, .52f);
                if (run_down(g, c.at, d, std::max(2.5f * c.size, 3.f)) && settle(c, r) && fits(c, 1.05f)) out.push_back(c);
            }
            break;
        }
    }
    return out;
}

// The height of a piece's own ground line. A single block is let in until its foot (`root` metres under that line at size
// 1) reaches the ground on the low side; a spread one lies along the slope, its blocks let in by a hand.
template <class Ground> float seat(const Ground& g, const Boulder& b, float root) {
    const float h = g(b.at.x, b.at.y);
    if (spread(b.kind)) return h - .30f * b.size;
    float low = h;
    const float r = .62f * reach(b.kind) * b.size;
    for (int k = 0; k < 8; ++k) low = std::min(low, g(b.at.x + r * std::cos(.7854f * float(k)), b.at.y + r * std::sin(.7854f * float(k))));
    return std::min(h - .25f * b.size, low + .55f * root * b.size);
}

}  // namespace vibe::giants
