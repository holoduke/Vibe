// river_bluff.h - THE HIGH CUT BANK BELOW THE RACE CIRCUIT (2026-12-25; docs/systems/water-and-vegetation.md "The river's
// bluff"). The owner: "the river banks near circuit are super ugly. make it nice. with actual sediments visible. create
// blender objects for that. horizontal. and wide enough". The station river cuts its valley's side through the circuit's
// levelled plain: 23 m down in 14 m, for 850 m - ground wearing a ground's texture stretched over a 57 degree wall.
// tools/rocks/make_formations.py --set banks models the bluff in pieces of 30 m (assets/river/banks.rockf); here is the
// rule that lays them along it:
//   * THE EDGE of the plain is followed as a line of one height over the ground (trace), kEdge under the plain;
//   * every piece hangs from the plain's level: its beds lie at the same height as the next one's, all along;
//   * THE NODES (nodes): the pieces' ends, about 27 m apart on a line that stands just so far out that the mean section
//     (kSec, the modeller's BANK_SEC) covers the ground behind it. Two neighbours share a node, and every piece's end is the
//     same section: they join in what looks like one more rill;
//   * where the wall sinks into the slope at either end, the last node is drawn back into the hill.
// No engine types: tests/test_river_bluff.cpp.
#pragma once
#include <glm/glm.hpp>
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <vector>

namespace vibe::bluff {

constexpr float kPlain = 60.0f;         // the circuit's levelled plain (circuit.places "ground flat 60")
constexpr float kH = 25.0f;             // m from the plain down to a piece's origin (make_formations.py BANK_H)
constexpr float kHalf = 15.0f;          // half a piece's length
constexpr int   kPieces = 9;            // the kit's variants
constexpr float kEdge = 2.0f;           // the edge's line: where the ground is this far under the plain
constexpr float kMinDrop = 13.0f;       // it is a bluff where the ground falls at least so far within kSpan
constexpr float kSpan = 17.0f;
constexpr float kFoot = 17.6f;          // so far out the wall goes into the ground at its foot
// The mean section (BANK_SEC): metres over the plain -> metres out from the plain's edge.
constexpr float kSec[][2] = { { -33.0f, 19.0f }, { -24.0f, 17.4f }, { -20.6f, 16.0f }, { -20.2f, 15.3f }, { -16.6f, 14.3f }, { -15.5f, 10.9f },
                              { -15.1f, 10.6f }, { -8.9f, 9.4f }, { -7.8f, 6.1f }, { -7.4f, 5.8f }, { 0.0f, 4.4f }, { 1.0f, 4.3f } };
inline float section(float h) {
    constexpr int n = int(sizeof(kSec) / sizeof(kSec[0]));
    if (h <= kSec[0][0]) return kSec[0][1];
    for (int i = 1; i < n; ++i)
        if (h <= kSec[i][0]) return kSec[i - 1][1] + (kSec[i][1] - kSec[i - 1][1]) * (h - kSec[i - 1][0]) / (kSec[i][0] - kSec[i - 1][0]);
    return kSec[n - 1][1];
}

// Within `m` metres of the circuit's prepared site (levels/city/places/northbank/circuit.places; northbank_bounds.glsl).
inline bool beside_circuit(glm::vec2 p, float m) { return p.x > 40.0f - m && p.x < 1230.0f + m && p.y > -4510.0f - m && p.y < -3490.0f + m; }

struct Placed {
    int       piece = 0;                // 0 .. kPieces - 1
    glm::vec2 at{ 0.0f };               // the piece's origin (x, z)
    float     y = 0.0f;                 // its height: the plain's level - kH
    float     yaw = 0.0f;               // its front (+z) looks along (sin yaw, cos yaw)
    glm::vec2 a{ 0.0f }, b{ 0.0f };     // its two nodes
};

template <class G> glm::vec2 downhill(const G& ground, glm::vec2 p, float r) {
    const glm::vec2 g(ground(p.x - r, p.y) - ground(p.x + r, p.y), ground(p.x, p.y - r) - ground(p.x, p.y + r));
    const float l = glm::length(g);
    return l > 1e-5f ? g / l : glm::vec2(0.0f);
}

template <class G> bool is_bluff(const G& ground, glm::vec2 p, glm::vec2 out, float plain) {
    const glm::vec2 q = p + out * kSpan, in = p - out * 11.0f;
    return ground(q.x, q.y) < plain - kEdge - kMinDrop && ground(in.x, in.y) > plain - 1.6f && ground(in.x, in.y) < plain + 4.0f;
}

// The plain's edge from `from` on, both ways, in steps of about 3 m: the river on its right or left hand alike, ordered so
// that the outside is always on the same side (out = (t.y, -t.x) for the way t it runs).
template <class G> std::vector<glm::vec2> trace(const G& ground, glm::vec2 from, float plain, float max_len = 1600.0f) {
    const float level = plain - kEdge;
    // onto the line, along the fall
    const auto settle = [&](glm::vec2 p, bool& ok) {
        const glm::vec2 d = downhill(ground, p, 3.0f);
        ok = glm::length(d) > 0.5f;
        if (!ok) return p;
        float lo = -12.0f, hi = 12.0f;
        ok = ground(p.x + d.x * lo, p.y + d.y * lo) > level && ground(p.x + d.x * hi, p.y + d.y * hi) < level;
        if (!ok) return p;
        for (int k = 0; k < 14; ++k) { const float m = 0.5f * (lo + hi); if (ground(p.x + d.x * m, p.y + d.y * m) > level) lo = m; else hi = m; }
        return p + d * (0.5f * (lo + hi));
    };
    bool ok = false;
    const glm::vec2 p0 = settle(from, ok);
    if (!ok) return {};
    std::vector<glm::vec2> side[2];
    for (int s = 0; s < 2; ++s) {
        glm::vec2 p = p0, t(0.0f);
        for (float len = 0.0f; len < max_len; len += 3.0f) {
            const glm::vec2 out = downhill(ground, p, 5.0f);
            glm::vec2 w = (s == 0 ? 1.0f : -1.0f) * glm::vec2(-out.y, out.x);      // (out = (w.y, -w.x) for s == 0)
            if (glm::length(t) > 0.5f) { w = glm::normalize(w + 0.8f * t); if (glm::dot(w, t) < 0.2f) break; }
            const glm::vec2 q = settle(p + w * 3.0f, ok);
            if (!ok || glm::length(q - p) < 1.0f || glm::length(q - p) > 7.0f || !is_bluff(ground, q, downhill(ground, q, 5.0f), plain)) break;
            t = glm::normalize(q - p);
            p = q;
            side[s].push_back(p);
        }
    }
    std::vector<glm::vec2> L(side[1].rbegin(), side[1].rend());
    L.push_back(p0);
    L.insert(L.end(), side[0].begin(), side[0].end());
    return L;
}

inline glm::vec2 out_of(glm::vec2 t) { return { t.y, -t.x }; }

// NO GAP BETWEEN TWO PIECES, DOWN TO THE FOOT (2026-12-29). Where the line of nodes turns at a node away from the outside (a nose), the two
// pieces there open like a fan: at the foot each has to reach kFoot * tan(half the turn) past the node. So far over what they do reach
// (kHalf less half the way to the other node) the turn at b is, in radians; <= 0: closed.
inline float opens(glm::vec2 a, glm::vec2 b, glm::vec2 c) {
    const float l0 = glm::length(b - a), l1 = glm::length(c - b);
    if (l0 < 1e-3f || l1 < 1e-3f) return 0.0f;
    const glm::vec2 t0 = (b - a) / l0, t1 = (c - b) / l1;
    const float turn = std::atan2(t0.x * t1.y - t0.y * t1.x, glm::dot(t0, t1));
    return turn - 2.0f * std::atan(std::fmax(kHalf - 0.5f * std::fmax(l0, l1), 0.0f) / kFoot);
}

// How far the edge's line has to be moved out for the section to stand clear of the ground, looking `out` from p.
template <class G> float need(const G& ground, glm::vec2 p, glm::vec2 out, float plain) {
    float n = -3.0f;
    for (const float h : { -2.5f, -5.5f, -7.4f, -10.5f, -13.0f, -15.1f, -18.0f, -20.2f }) {
        const float level = plain + h;
        float o = -8.0f;
        while (o < 40.0f && ground(p.x + out.x * o, p.y + out.y * o) > level) o += 1.0f;
        float lo = o - 1.0f, hi = o;
        for (int k = 0; k < 6; ++k) { const float m = 0.5f * (lo + hi); if (ground(p.x + out.x * m, p.y + out.y * m) > level) lo = m; else hi = m; }
        n = std::fmax(n, hi - section(h) + 0.9f);
    }
    return std::clamp(n, -3.0f, 9.0f);
}

template <class G> std::vector<Placed> lay(const G& ground, const std::vector<glm::vec2>& line, float plain) {
    std::vector<Placed> out;
    const int n = int(line.size());
    if (n < 16) return out;
    std::vector<float> s(size_t(n), 0.0f);
    for (int i = 1; i < n; ++i) s[size_t(i)] = s[size_t(i - 1)] + glm::length(line[size_t(i)] - line[size_t(i - 1)]);
    const auto on = [&](float d) {
        d = std::clamp(d, 0.0f, s.back());
        const int i = std::clamp(int(std::upper_bound(s.begin(), s.end(), d) - s.begin()), 1, n - 1);
        return glm::mix(line[size_t(i - 1)], line[size_t(i)], (d - s[size_t(i - 1)]) / std::fmax(s[size_t(i)] - s[size_t(i - 1)], 1e-4f));
    };
    const auto way = [&](float d) { const glm::vec2 t = on(d + 13.0f) - on(d - 13.0f); return t / std::fmax(glm::length(t), 1e-4f); };
    // The nodes: 27.4 m apart (the ends are drawn back between two pieces), nearer where the line turns outward - the
    // fronts of two pieces open like a fan there.
    std::vector<float> at{ 0.0f };
    while (at.back() < s.back() - 8.0f) {
        const float d0 = at.back();
        const glm::vec2 t0 = way(d0), t1 = way(d0 + 27.0f);
        const float turn = std::asin(std::clamp(t0.x * t1.y - t0.y * t1.x, -1.0f, 1.0f));      // (> 0: away from the outside - a nose of the plain)
        const float want = 2.0f * kHalf - 2.6f - 27.0f * std::clamp(turn, 0.0f, 0.5f);
        float d = d0 + 6.0f;
        while (d < s.back() && glm::length(on(d) - on(d0)) < want) d += 0.5f;
        at.push_back(std::fmin(d, s.back()));
    }
    const int m = int(at.size());
    if (m < 3) return out;
    std::vector<glm::vec2> normal(size_t(m), glm::vec2(0.0f)), node(size_t(m), glm::vec2(0.0f));
    for (int k = 0; k < m; ++k) {
        normal[size_t(k)] = out_of(way(at[size_t(k)]));
        node[size_t(k)] = on(at[size_t(k)]) + normal[size_t(k)] * need(ground, on(at[size_t(k)]), normal[size_t(k)], plain);
    }
    // ... and out as far as the ground between two of them asks for
    for (int pass = 0; pass < 3; ++pass)
        for (int k = 0; k + 1 < m; ++k) {
            const glm::vec2 a = node[size_t(k)], b = node[size_t(k + 1)], o = out_of(glm::normalize(b - a));
            float worst = -9.0f;
            for (int i = 1; i < 8; ++i) worst = std::fmax(worst, need(ground, glm::mix(a, b, float(i) / 8.0f), o, plain));
            if (worst <= 0.05f) continue;
            worst = std::fmin(worst, 5.0f);
            node[size_t(k)] += o * worst * 0.6f; node[size_t(k + 1)] += o * worst * 0.6f;
        }
    // ... and none so far out of its neighbours' line that the wall opens there: the neighbours come out as well (the deck
    // reaches 13 m back over the plain).
    std::vector<float> extra(size_t(m), 0.0f);
    for (int pass = 0; pass < 240; ++pass) {
        bool open = false;
        for (int k = 1; k + 1 < m; ++k) {
            if (opens(node[size_t(k - 1)], node[size_t(k)], node[size_t(k + 1)]) <= 0.0f) continue;
            for (const int j : { k - 1, k + 1 })
                if (extra[size_t(j)] < 7.0f) { node[size_t(j)] += normal[size_t(j)] * 0.1f; extra[size_t(j)] += 0.1f; open = true; }
        }
        if (!open) break;
    }
    // Both ends of the bluff die into the hill: the last piece SWINGS inland round its inner node until the end's section lies in the
    // ground. The section is the one the end piece will have there, so it is asked again with every step (the piece turns with it).
    // Swung by `turn` it stands so near the next node that the two still close at the foot (opens) and no nearer: what a piece
    // reaches past a node stands out there with its cut end. (2026-12-29: the end was drawn straight back, up to 18 m; where the
    // line's last stretch was short the piece stood across it, seven metres of its end in the open.)
    const auto bury = [&](glm::vec2& end, glm::vec2 next, glm::vec2 nrm, float hand) {
        const glm::vec2 from = glm::normalize(end - next), in_ = -glm::normalize(nrm - from * glm::dot(nrm, from));
        for (float turn = 0.25f; turn <= 1.0f; turn += 0.05f) {
            end = next + (from * std::cos(turn) + in_ * std::sin(turn)) * (2.0f * (kHalf - kFoot * std::tan(0.5f * turn)) - 0.4f);
            const glm::vec2 o = out_of(glm::normalize(next - end) * hand);
            bool in = true;
            for (const float h : { -3.0f, -5.0f, -7.4f, -10.5f, -13.0f, -15.1f }) {
                const glm::vec2 q = end + o * section(h);
                in = in && ground(q.x, q.y) > plain + h;
            }
            if (in) return;
        }
    };
    bury(node.front(), node[1], normal.front(), 1.0f);
    bury(node.back(), node[size_t(m - 2)], normal.back(), -1.0f);
    int used[kPieces];                  // (where in the row each variant stood last: none again within four)
    for (int& u : used) u = -99;
    for (int k = 0; k + 1 < m; ++k) {
        const glm::vec2 a = node[size_t(k)], b = node[size_t(k + 1)], o = out_of(glm::normalize(b - a));
        Placed P;
        P.a = a; P.b = b;
        P.at = 0.5f * (a + b);
        P.y = plain - kH;
        P.yaw = std::atan2(o.x, o.y);
        uint32_t h = uint32_t(int(std::floor(P.at.x))) * 73856093u ^ uint32_t(int(std::floor(P.at.y))) * 19349663u;
        h ^= h >> 13; h *= 0x5bd1e995u; h ^= h >> 15;
        P.piece = int(h % uint32_t(kPieces));
        while (k - used[P.piece] <= 4) P.piece = (P.piece + 1) % kPieces;
        used[P.piece] = k;
        out.push_back(P);
    }
    return out;
}

// Whether a circle at p touches a piece's footprint (its deck behind the edge, its foot in front).
inline bool covers(const std::vector<Placed>& L, glm::vec2 p, float r) {
    for (const Placed& P : L) {
        const glm::vec2 o(std::sin(P.yaw), std::cos(P.yaw)), t(o.y, -o.x), d = p - P.at;
        const float x = glm::dot(d, t), z = glm::dot(d, o);
        if (std::abs(x) < kHalf + r && z > -4.0f - r && z < kFoot + r) return true;
    }
    return false;
}

}  // namespace vibe::bluff
