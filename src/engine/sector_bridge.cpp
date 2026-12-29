// A road's bridge over a river: sector_bridge.h.
#include "engine/sector_bridge.h"
#include "engine/sector_tunnel_kit.h"

namespace vibe::sector_roads {
using namespace kit;
namespace {
constexpr float kArch = 16.5f, kPier = 2.4f, kEndWall = 4.5f;      // m: about how wide an arch is, how thick a pier, how much of it is solid at its ends
constexpr float kRing = 0.62f, kUnder = 1.15f, kSpring = 0.9f;     // m: the ring of an arch; from the road's edge down to its crown; from the water up to where it begins
constexpr float kNose = 1.35f, kDeep = 4.0f, kBand = 0.24f;        // m: how far a pier's nose stands out; how far it all goes down under the water; the band at the road's height
enum : uint32_t { kDressed = 48, kMortar = 60, kSill = 61 };      // (shaders/tunnel_stone.glsl)

struct Arch { float c, h, crown, cy, R; };      // its middle (m along), half its width, its crown's height, its circle's middle and radius
struct Plan {
    const Where& at; float a, b, W, spring; std::vector<Arch> v;
    float edge(float u) const { return 0.5f * (at.spot(u, 1.0f).edge.y + at.spot(u, -1.0f).edge.y); }
    float half(float u) const { return at.spot(u, 1.0f).w + kBridgeOut; }
    // a point x metres right of its middle at a height
    glm::vec3 p(float u, float x, float y) const { const At q = at.spot(u, 1.0f); return { q.edge.x + q.out.x * (x - q.w), y, q.edge.z + q.out.y * (x - q.w) }; }
    glm::vec3 on(float u) const { const At q = at.spot(u, 1.0f); return { q.on.x, 0.0f, q.on.y }; }
    // Its face at `u`: x along it, y the height, z out of it. `k`: 1 where x runs the way the road does, else -1.
    Frame face(float u, float e, float& k, float out = kBridgeOut, bool inward = false) const {
        const At q = at.spot(u, e); const glm::vec3 n(q.out.x, 0.0f, q.out.y); glm::vec3 o = put(q, out, 0.0f); o.y = 0.0f;
        const Frame F = facing(o, inward ? -n : n); k = glm::dot(F.x, glm::vec3(q.on.x, 0.0f, q.on.y)) < 0.0f ? -1.0f : 1.0f; return F;
    }
    // how far from an arch's middle its opening goes at a height, `more` wider all round; 0: over it
    static float wide(const Arch& A, float y, float spring, float more) { if (y <= spring) return A.h; const float d = y - A.cy, r = A.R + more; return d >= r ? 0.0f : std::sqrt(r * r - d * d); }
    static float over(const Arch& A, float u, float more) { const float d = u - A.c, r = A.R + more; return A.cy + std::sqrt(std::max(r * r - d * d, 0.0f)); }
    // where on it a stone lies, for its weather: which piece of the picture, how high the wall's top is over the water
    glm::vec2 uv(uint32_t id, float u) const { const float x = u - a; return { 32.0f * float(id) + (x - 28.0f * std::floor(x / 28.0f)) - 14.0f, -64.0f * std::round(4.0f * std::max(edge(u) + kBridgeWall - W, 1.0f)) - W }; }
};
Plan plan(const Where& at, const Bridge& B) {
    Plan P{ at, std::max(B.a, 0.0f), std::min(B.b, at.length()), B.water, 0.0f, {} };
    const float in = std::max(P.b - P.a - 2.0f * kEndWall, 6.0f); const int n = std::max(1, int(std::lround((in + kPier) / (kArch + kPier)))); const float s = (in - float(n - 1) * kPier) / float(n);
    float low = 1e9f;
    for (int i = 0; i < n; ++i) { const float c = P.a + kEndWall + (0.5f + float(i)) * s + float(i) * kPier; P.v.push_back({ c, 0.5f * s, P.edge(c) - kUnder, 0.0f, 0.0f }); low = std::min(low, P.v.back().crown); }
    P.spring = std::max(std::min(P.W + kSpring, low - 0.8f), low - 0.5f * s);
    for (Arch& A : P.v) { const float r = std::min(A.crown - P.spring, A.h); A.R = (A.h * A.h + r * r) / (2.0f * r); A.cy = A.crown - A.R; }
    return P;
}
uint32_t pick(uint32_t seed) { return uint32_t(part(401u, seed) * 47.99f); }

// THE BRIDGE AS PLAIN FACES: its sides with the arches left out, the arches from under, its piers, its walls. `quad`: four corners, the way it looks,
// and where they lie on it (m along from an arch's middle, height).
template <class Quad> void shell(const Plan& P, int cuts, const Quad& quad) {
    const float foot = P.W - kDeep; const auto top = [&](float u) { return P.edge(u) + kBridgeWall; };
    const auto H = [&](float u) { return P.half(u); };
    for (size_t k = 0; k < P.v.size(); ++k) {
        const Arch& A = P.v[k]; const float from = k ? 0.5f * (P.v[k - 1].c + P.v[k - 1].h + A.c - A.h) : P.a, to = k + 1 < P.v.size() ? 0.5f * (A.c + A.h + P.v[k + 1].c - P.v[k + 1].h) : P.b;
        std::vector<glm::vec2> v{ { from, foot }, { A.c - A.h, foot } };      // (along, where the wall begins)
        for (int i = 0; i <= cuts; ++i) { const float t = kPi * (float(i) / float(cuts) - 0.5f), u = A.c + A.h * std::sin(t); v.push_back({ u, i == 0 || i == cuts ? P.spring : Plan::over(A, u, 0.0f) }); }
        v.push_back({ A.c + A.h, foot }); v.push_back({ to, foot });
        for (size_t i = 1; i < v.size(); ++i) {
            const glm::vec2 a = v[i - 1], b = v[i];
            if (b.x - a.x > 1e-3f) for (const float e : { -1.0f, 1.0f }) { const At q = P.at.spot(0.5f * (a.x + b.x), e);
                quad(P.p(a.x, e * H(a.x), a.y), P.p(b.x, e * H(b.x), b.y), P.p(b.x, e * H(b.x), top(b.x)), P.p(a.x, e * H(a.x), top(a.x)), glm::vec3(q.out.x, 0, q.out.y), glm::vec2(a.x - A.c, a.y), glm::vec2(b.x - A.c, b.y), glm::vec2(b.x - A.c, top(b.x)), glm::vec2(a.x - A.c, top(a.x))); }
            if (i < 2 || i + 1 >= v.size()) continue;
            // (under the arch, and the piers' sides)
            const glm::vec3 on = P.on(A.c); const float um = 0.5f * (a.x + b.x), ym = 0.5f * (a.y + b.y);
            const glm::vec3 n = std::abs(b.x - a.x) < 1e-3f ? on * (um < A.c ? 1.0f : -1.0f) : glm::normalize(on * (A.c - um) + glm::vec3(0, A.cy - ym, 0));
            quad(P.p(a.x, -H(a.x), a.y), P.p(a.x, H(a.x), a.y), P.p(b.x, H(b.x), b.y), P.p(b.x, -H(b.x), b.y), n, glm::vec2(-H(a.x), a.y), glm::vec2(H(a.x), a.y), glm::vec2(H(b.x), b.y), glm::vec2(-H(b.x), b.y));
        }
        if (k) for (const float e : { -1.0f, 1.0f }) {      // a pier's nose
            const float u0 = P.v[k - 1].c + P.v[k - 1].h, u1 = A.c - A.h, um = 0.5f * (u0 + u1), y1 = P.spring + 0.35f, y2 = y1 + 1.3f; const float x0 = e * H(um), x1 = e * (H(um) + kNose); const At q = P.at.spot(um, e); const glm::vec3 o(q.out.x, 0, q.out.y), on = P.on(um);
            for (const float s : { -1.0f, 1.0f }) { const float u = s < 0.0f ? u0 : u1; const glm::vec3 n = glm::normalize(on * s * kNose + o * (0.5f * kPier));
                quad(P.p(u, x0, foot), P.p(um, x1, foot), P.p(um, x1, y1), P.p(u, x0, y1), n, glm::vec2(0, foot), glm::vec2(1.8f, foot), glm::vec2(1.8f, y1), glm::vec2(0, y1));
                quad(P.p(u, x0, y1), P.p(um, x1, y1), P.p(um + s * 0.02f, x0, y2), P.p(um + s * 0.04f, x0, y2), glm::normalize(n + glm::vec3(0, 0.75f, 0)), glm::vec2(0, y1), glm::vec2(1.8f, y1), glm::vec2(1.2f, y2), glm::vec2(1.18f, y2)); }
        }
    }
    // its walkways, its walls from inside and on top, and across its ends
    const int m = std::max(2, int((P.b - P.a) / 6.0f));
    for (int i = 0; i < m; ++i) for (const float e : { -1.0f, 1.0f }) {
        const float u0 = glm::mix(P.a, P.b, float(i) / float(m)), u1 = glm::mix(P.a, P.b, float(i + 1) / float(m)); const At q = P.at.spot(u0, e), r = P.at.spot(u1, e); const glm::vec3 o(q.out.x, 0, q.out.y), up(0, 1, 0);
        const glm::vec2 z(0.0f);
        quad(put(q, 0.03f, -0.2f), put(r, 0.03f, -0.2f), put(r, 0.05f, kKerb), put(q, 0.05f, kKerb), -o, z, z, z, z);
        quad(put(q, 0.05f, kKerb), put(r, 0.05f, kKerb), put(r, kBridgeWalk, kKerb), put(q, kBridgeWalk, kKerb), up, z, z, z, z);
        quad(put(q, kBridgeWalk, kKerb), put(r, kBridgeWalk, kKerb), put(r, kBridgeWalk, kBridgeWall), put(q, kBridgeWalk, kBridgeWall), -o, z, z, z, z);
        quad(put(q, kBridgeWalk, kBridgeWall), put(r, kBridgeWalk, kBridgeWall), put(r, kBridgeOut, kBridgeWall), put(q, kBridgeOut, kBridgeWall), up, z, z, z, z);
    }
    for (const bool last : { false, true }) { const float u = last ? P.b : P.a, h = H(u), w = h - kBridgeOut, y = P.edge(u); const glm::vec3 n = P.on(u) * (last ? 1.0f : -1.0f); const glm::vec2 z(0.0f);
        quad(P.p(u, -h, foot), P.p(u, h, foot), P.p(u, h, y - 0.36f), P.p(u, -h, y - 0.36f), n, z, z, z, z);
        for (const float e : { -1.0f, 1.0f }) { quad(P.p(u, e * w, y - 0.36f), P.p(u, e * (w + kBridgeWalk), y - 0.36f), P.p(u, e * (w + kBridgeWalk), y + kKerb), P.p(u, e * w, y + kKerb), n, z, z, z, z);
                                                quad(P.p(u, e * (w + kBridgeWalk), y - 0.36f), P.p(u, e * h, y - 0.36f), P.p(u, e * h, y + kBridgeWall), P.p(u, e * (w + kBridgeWalk), y + kBridgeWall), n, z, z, z, z); } }
}

const char* tone(uint32_t seed) { const float t = part(211u, seed); return t < 0.45f ? "s.b_stone" : t < 0.78f ? "s.b_stone2" : "s.b_stone3"; }
// A stone in a wall: from .. to along it at its foot and at its top.
void stone(Text& T, const Frame& F, float k, float u, float a0, float a1, float b0, float b1, float y0, float y1, const char* m, float z1, float bevel, float rough, uint32_t seed, glm::vec2 uv) {
    const auto j = [&](uint32_t c) { return 0.005f + 0.010f * part(521u + c, seed); };
    Corners q{ { k * (a0 - u + j(0)), y0 + j(1) }, { k * (a1 - u - j(2)), y0 + j(3) }, { k * (b1 - u - j(4)), y1 - j(5) }, { k * (b0 - u + j(6)), y1 - j(7) } };
    if (k < 0.0f) { std::swap(q.a, q.b); std::swap(q.c, q.d); }
    slab(T, m, F, q, -0.01f, z1, bevel, rough, seed, uv);
}

void sides(Text& T, const Plan& P, float e) {
    const uint32_t es = e > 0.0f ? 1u : 0u; float k;
    const auto top = [&](float u) { return P.edge(u) - 0.10f; };
    // the mortar behind the stones
    std::vector<glm::vec2> v; v.push_back({ P.a, P.W - kDeep });
    for (const Arch& A : P.v) { v.push_back({ A.c - A.h, P.W - kDeep }); for (int i = 0; i <= 20; ++i) { const float u = A.c + A.h * std::sin(kPi * (float(i) / 20.0f - 0.5f)); v.push_back({ u, Plan::over(A, u, 0.28f) }); } v.push_back({ A.c + A.h, P.W - kDeep }); }
    v.push_back({ P.b, P.W - kDeep });
    for (size_t i = 1; i < v.size(); ++i) for (int s = 0, m = std::max(1, int((v[i].x - v[i - 1].x) / 1.6f)); s < m; ++s) {
        const glm::vec2 a = glm::mix(v[i - 1], v[i], float(s) / float(m)), b = glm::mix(v[i - 1], v[i], float(s + 1) / float(m)); if (b.x - a.x < 1e-3f) continue;
        const float u = 0.5f * (a.x + b.x); const Frame F = P.face(u, e, k); const glm::vec2 uv = P.uv(kMortar, u);
        const auto V = [&](float x, float y) { return Text::V{ F.p(k * (x - u), y, 0.0f), F.z, uv + glm::vec2(x - u, y) }; };
        T.curved("s.b_mortar", V(a.x, a.y), V(b.x, b.y), V(b.x, top(b.x)), V(a.x, top(a.x)));
    }
    // the courses, level: from where the arches spring up and down, between one arch's ring and the next one's
    std::vector<float> ys{ P.spring }; float high = -1e9f; for (int i = 0; i <= 8; ++i) high = std::max(high, top(glm::mix(P.a, P.b, float(i) / 8.0f)));
    for (int r = 0; ys.back() < high; ++r) ys.push_back(ys.back() + 0.37f + 0.10f * part(77u, uint32_t(r)));
    for (int r = 0; ys.front() > P.W - 1.6f; ++r) ys.insert(ys.begin(), ys.front() - 0.37f - 0.10f * part(78u, uint32_t(r)));
    for (size_t g = 0; g <= P.v.size(); ++g) {
        const Arch* L = g ? &P.v[g - 1] : nullptr; const Arch* R = g < P.v.size() ? &P.v[g] : nullptr;
        for (size_t r = 1; r < ys.size(); ++r) {
            const float y0 = ys[r - 1], y1 = ys[r]; if (L && R && y1 < P.spring + 0.01f) continue;      // (there the pier's nose stands)
            const float mid = 0.5f * (y0 + y1); const auto lo = [&](float y) { return L ? L->c + Plan::wide(*L, mid < P.spring ? P.spring - 1.0f : std::max(y, P.spring + 0.001f), P.spring, kRing - 0.04f) : P.a; };
            const auto hi = [&](float y) { return R ? R->c - Plan::wide(*R, mid < P.spring ? P.spring - 1.0f : std::max(y, P.spring + 0.001f), P.spring, kRing - 0.04f) : P.b; };
            const float l0 = lo(y0), l1 = lo(y1), h0 = hi(y0), h1 = hi(y1), last = std::max(h0, h1); float x = std::min(l0, l1) - (r % 2 ? 0.42f : 0.0f);
            for (int s = 0; x < last && s < 400; ++s) {
                const uint32_t seed = uint32_t(g * 65536 + r * 1024 + size_t(s) * 2 + es); const float w = 0.60f + 0.68f * part(131u, seed), n = last - (x + w) < 0.40f ? last : x + w;
                const float a0 = std::clamp(x, l0, h0), a1 = std::clamp(n, l0, h0), b0 = std::clamp(x, l1, h1), b1 = std::clamp(n, l1, h1), u = 0.25f * (a0 + a1 + b0 + b1), t = std::min(y1, top(u));
                x = n;
                if (std::max(a1 - a0, b1 - b0) < 0.12f || t - y0 < 0.09f) continue;
                const float f = (t - y0) / (y1 - y0); const Frame F = P.face(u, e, k);
                stone(T, F, k, u, a0, a1, glm::mix(a0, b0, f), glm::mix(a1, b1, f), y0, t, tone(seed), 0.035f + 0.045f * part(311u, seed), 0.020f, 0.030f + 0.045f * part(331u, seed), seed, P.uv(pick(seed), u));
            }
        }
    }
    // the rings
    for (size_t q = 0; q < P.v.size(); ++q) {
        const Arch& A = P.v[q]; const float half = std::asin(std::min(A.h / A.R, 1.0f)); const int n = std::max(9, int(std::lround(2.0f * half * A.R / 0.50f)) | 1);
        for (int i = 0; i < n; ++i) {
            const bool key = i == n / 2; const uint32_t seed = uint32_t(9000 + q * 200 + size_t(i)) * 2u + es; const float t0 = glm::mix(-half, half, (float(i) + 0.014f) / float(n)), t1 = glm::mix(-half, half, (float(i + 1) - 0.014f) / float(n)), thick = key ? kRing + 0.16f : i % 2 ? kRing + 0.06f : kRing - 0.04f;
            const float u = A.c + A.R * std::sin(0.5f * (t0 + t1)); const Frame F = P.face(u, e, k);
            const auto at = [&](float t, float more) { return glm::vec2(k * (A.c + (A.R + more) * std::sin(t) - u), A.cy + (A.R + more) * std::cos(t)); };
            Corners c{ at(t0, 0.0f), at(t1, 0.0f), at(t1, thick), at(t0, thick) }; if (k < 0.0f) { std::swap(c.a, c.b); std::swap(c.c, c.d); }
            slab(T, "s.b_dressed", F, c, -0.02f, (key ? 0.17f : 0.10f) + 0.02f * part(611u, seed), 0.020f, 0.014f, seed, P.uv(kDressed + seed % 12u, u));
        }
    }
    // the band at the road's height, the wall over it, its coping
    const int n = std::max(2, int(std::lround((P.b - P.a) / 1.2f)));
    for (int i = 0; i < n; ++i) {
        const float u0 = glm::mix(P.a, P.b, float(i) / float(n)), u1 = glm::mix(P.a, P.b, float(i + 1) / float(n)), u = 0.5f * (u0 + u1), y = P.edge(u); const uint32_t seed = uint32_t(20000 + i) * 2u + es;
        float ki; const Frame O = P.face(u, e, k), G = P.face(u, e, ki, kBridgeWalk, true);
        stone(T, O, k, u, u0, u1, u0, u1, y - 0.10f, y - 0.10f + kBand, "s.b_dressed", 0.13f, 0.022f, 0.010f, seed, P.uv(kDressed + seed % 12u, u));
        for (const bool in : { false, true }) {      // (the mortar behind them: nothing is seen through a joint)
            const Frame& F = in ? G : O; const float kk = in ? ki : k; const glm::vec2 uv = P.uv(kMortar, u); const auto V = [&](float x, float h) { return Text::V{ F.p(kk * (x - u), P.edge(x) + h, 0.002f), F.z, uv + glm::vec2(x - u, y + h) }; };
            T.curved("s.b_mortar", V(u0, 0.02f), V(u1, 0.02f), V(u1, 1.035f), V(u0, 1.035f));
        }
        for (int r = 0; r < 2; ++r) for (int s = 0; s < 2; ++s) {      // (two courses of two stones outside and inside, the joints a half apart)
            const float y0 = y + 0.14f + 0.44f * float(r), y1 = y0 + 0.44f, o = r ? 0.30f : 0.0f, a = std::max(u0 + 0.6f * float(s) + o, P.a), b = std::min(a + 0.6f, P.b); const uint32_t sd = seed * 8u + uint32_t(r * 2 + s);
            if (b - a < 0.15f) continue;
            stone(T, O, k, u, a, b, a, b, y0, y1, tone(sd), 0.02f + 0.03f * part(311u, sd), 0.018f, 0.030f, sd, P.uv(pick(sd), u));
            stone(T, G, ki, u, a, b, a, b, y0, y1, tone(sd + 7u), 0.0f + 0.02f * part(313u, sd), 0.015f, 0.018f, sd + 7u, P.uv(pick(sd + 7u), u));
        }
        const At q = P.at.spot(u, e); const glm::vec3 on(q.on.x, 0, q.on.y), up(0, 1, 0);
        const Frame C{ put(q, 0.5f * (kBridgeWalk + kBridgeOut), 1.02f), on, glm::cross(up, on), up }; const float w = 0.5f * (u1 - u0) - 0.006f;
        slab(T, "s.b_dressed", C, { { -w, -0.29f }, { w, -0.29f }, { w, 0.29f }, { -w, 0.29f } }, 0.0f, kBridgeWall - 1.02f + 0.01f * part(613u, seed), 0.028f, 0.0f, seed, P.uv(kDressed + (seed * 5u) % 12u, u));
        // the walkway: a kerb of long stones, slabs behind it
        const auto flat = [&](float o0, float o1, float y0, float y1, glm::vec3 nn, uint32_t id) {
            const At s0 = P.at.spot(u0 + 0.004f, e), s1 = P.at.spot(u1 - 0.004f, e); const glm::vec2 uv = P.uv(id, u);
            T.curved("s.b_walk", { put(s0, o0, y0), nn, uv + glm::vec2(-w, P.W + 3.0f + o0) }, { put(s1, o0, y0), nn, uv + glm::vec2(w, P.W + 3.0f + o0) }, { put(s1, o1, y1), nn, uv + glm::vec2(w, P.W + 3.0f + o1) }, { put(s0, o1, y1), nn, uv + glm::vec2(-w, P.W + 3.0f + o1) });
        };
        const glm::vec3 in(-q.out.x, 0, -q.out.y);
        flat(0.02f, 0.02f, -0.22f, kKerb - 0.02f, in, kSill); flat(0.02f, 0.045f, kKerb - 0.02f, kKerb, glm::normalize(in + up), kSill); flat(0.045f, 0.27f, kKerb, kKerb, up, kSill); flat(0.28f, kBridgeWalk + 0.02f, kKerb, kKerb + 0.004f, up, kSill);
    }
    // a pillar at either end
    for (const bool last : { false, true }) {
        const float u = last ? P.b - 0.36f : P.a + 0.36f; const At q = P.at.spot(u, e); const glm::vec3 o = put(q, 0.5f * (kBridgeWalk + kBridgeOut), 0.0f), on(q.on.x, 0, q.on.y), out(q.out.x, 0, q.out.y), up(0, 1, 0);
        int s = 0;
        for (const glm::vec3& n : { on, -on, out, -out }) { const Frame F = facing(o + n * 0.36f, n); ++s;
            for (int r = 0; r < 4; ++r) slab(T, "s.b_dressed", F, { { -0.375f, -0.35f + 0.42f * float(r) + 0.005f }, { 0.375f, -0.35f + 0.42f * float(r) + 0.005f }, { 0.375f, 0.07f + 0.42f * float(r) - 0.005f }, { -0.375f, 0.07f + 0.42f * float(r) - 0.005f } }, -0.02f, 0.02f, 0.018f, 0.012f, uint32_t(700 + s * 8 + r), P.uv(kDressed + uint32_t(s + r) % 12u, u)); }
        const Frame C{ o + up * 1.33f, on, glm::cross(up, on), up }; slab(T, "s.b_dressed", C, { { -0.46f, -0.46f }, { 0.46f, -0.46f }, { 0.46f, 0.46f }, { -0.46f, 0.46f } }, 0.0f, 0.15f, 0.035f, 0.0f, 5u, P.uv(kDressed + 7u, u));
    }
}

// Under the arches, the piers' sides, and their noses.
void under(Text& T, const Plan& P) {
    for (size_t q = 0; q < P.v.size(); ++q) {
        const Arch& A = P.v[q]; const float half = std::asin(std::min(A.h / A.R, 1.0f)), H = P.half(A.c); const int n = std::max(9, int(std::lround(2.0f * half * A.R / 0.50f)) | 1), m = std::max(4, int(std::lround(2.0f * H / 0.95f))); const glm::vec3 on = P.on(A.c);
        for (int i = 0; i < n; ++i) for (int j = 0; j < m; ++j) {
            const float t0 = glm::mix(-half, half, float(i) / float(n)), t1 = glm::mix(-half, half, float(i + 1) / float(n)), o = i % 2 ? 0.47f : 0.0f, x0 = std::clamp(-H + 2.0f * H * float(j) / float(m) + (j ? o : 0.0f), -H, H), x1 = std::clamp(-H + 2.0f * H * float(j + 1) / float(m) + (j + 1 < m ? o : 0.0f), -H, H);
            const uint32_t seed = uint32_t(40000 + q * 4000 + size_t(i * 40 + j)); const float in = 0.018f * part(911u, seed); const glm::vec2 uv = P.uv(pick(seed), A.c);
            const auto V = [&](float t, float x) { return Text::V{ P.p(A.c + (A.R - in) * std::sin(t), x, A.cy + (A.R - in) * std::cos(t)), glm::normalize(on * -std::sin(t) + glm::vec3(0, -std::cos(t), 0)), uv + glm::vec2(x - 0.5f * (x0 + x1), A.cy + A.R * std::cos(t)) }; };
            T.curved(tone(seed), V(t0, x0), V(t0, x1), V(t1, x1), V(t1, x0));
        }
        for (const float s : { -1.0f, 1.0f }) {      // (the wall it stands on, either side)
            const float u = A.c + s * A.h, H2 = P.half(u); const glm::vec3 nn = P.on(u) * -s; glm::vec3 o = P.p(u, 0.0f, 0.0f); o.y = 0.0f; const Frame F = facing(o, nn);
            int r = 0;
            for (float y = P.spring; y > P.W - 1.8f; y -= 0.46f, ++r) for (int j = -1; j < m; ++j) {
                const float w = 2.0f * H2 / float(m), x0 = std::clamp(-H2 + w * (float(j) + (r % 2 ? 0.5f : 0.0f)), -H2, H2), x1 = std::clamp(-H2 + w * (float(j) + (r % 2 ? 1.5f : 1.0f)), -H2, H2); if (x1 - x0 < 0.1f) continue;
                const uint32_t seed = uint32_t(60000 + q * 4000 + size_t(r * 40 + j + 1)) * 2u + (s > 0 ? 1u : 0u); const bool impost = r == 0;
                slab(T, impost ? "s.b_dressed" : tone(seed), F, { { x0 + 0.007f, y - 0.453f }, { x1 - 0.007f, y - 0.453f }, { x1 - 0.007f, y - 0.007f }, { x0 + 0.007f, y - 0.007f } }, -0.02f, impost ? 0.10f : 0.02f + 0.03f * part(311u, seed), 0.02f, impost ? 0.0f : 0.03f, seed, P.uv(impost ? kDressed + seed % 12u : pick(seed), u));
            }
            const glm::vec2 uv = P.uv(kMortar, u); const auto V = [&](float x, float y) { return Text::V{ F.p(x, y, 0.0f), F.z, uv + glm::vec2(x, y) }; };
            T.curved("s.b_mortar", V(-H2, P.W - kDeep), V(H2, P.W - kDeep), V(H2, P.spring), V(-H2, P.spring));
        }
        if (q) for (const float e : { -1.0f, 1.0f }) {
            const float u0 = P.v[q - 1].c + P.v[q - 1].h, u1 = A.c - A.h, um = 0.5f * (u0 + u1), x0 = P.half(um), y1 = P.spring + 0.35f; const At a = P.at.spot(um, e); const glm::vec3 out(a.out.x, 0, a.out.y);
            for (const float s : { -1.0f, 1.0f }) {
                const glm::vec3 root = P.p(s < 0 ? u0 : u1, e * x0, 0.0f), tip = P.p(um, e * (x0 + kNose), 0.0f), d = glm::normalize(tip - root); glm::vec3 nn = glm::cross(d, glm::vec3(0, 1, 0)); if (glm::dot(nn, out) < 0.0f) nn = -nn;
                const Frame F = facing(0.5f * (root + tip), nn); const float l = 0.5f * glm::distance(root, tip); int r = 0;
                for (float y = y1; y > P.W - 1.9f; y -= 0.44f, ++r) for (int j = 0; j < 2; ++j) {
                    const float c = r % 2 ? 0.25f : -0.25f, b0 = j ? c : -l - 0.02f, b1 = j ? l + 0.02f : c; const uint32_t seed = uint32_t(80000 + q * 400 + size_t(r * 8 + j * 4 + (s > 0 ? 2 : 0) + (e > 0 ? 1 : 0)));
                    slab(T, "s.b_dressed", F, { { b0 + 0.006f, y - 0.434f }, { b1 - 0.006f, y - 0.434f }, { b1 - 0.006f, y - 0.006f }, { b0 + 0.006f, y - 0.006f } }, -0.03f, 0.03f, 0.016f, 0.020f, seed, P.uv(kDressed + seed % 12u, um));
                }
                // its cap, up to the wall
                const float y2 = y1 + 1.3f; const glm::vec3 r0 = P.p(s < 0 ? u0 - 0.05f : u1 + 0.05f, e * x0, y1), t0 = P.p(um, e * (x0 + kNose + 0.07f), y1), p1 = P.p(um, e * x0, y2), p0 = P.p(um + s * 0.10f, e * x0, y2 - 0.02f), nc = glm::normalize(nn + glm::vec3(0, 0.95f, 0)); const glm::vec2 uv = P.uv(kDressed + 3u, um);
                T.curved("s.b_dressed", { r0, nc, uv + glm::vec2(0, y1) }, { t0, nc, uv + glm::vec2(1.8f, y1) }, { p1, nc, uv + glm::vec2(1.2f, y2) }, { p0, nc, uv + glm::vec2(1.1f, y2) });
                T.curved("s.b_dressed", { r0, nn, uv + glm::vec2(0, y1) }, { t0, nn, uv + glm::vec2(1.8f, y1) }, { t0 - glm::vec3(0, 0.12f, 0), nn, uv + glm::vec2(1.8f, y1 - 0.12f) }, { r0 - glm::vec3(0, 0.12f, 0), nn, uv + glm::vec2(0, y1 - 0.12f) });
            }
        }
    }
}
}  // namespace

std::atomic<float>& bridge_who() { static std::atomic<float> y{ 1e9f }; return y; }

bool bridged(const Line& l, float u) { return std::any_of(l.bridges.begin(), l.bridges.end(), [&](const Bridge& b) { return u > b.a && u < b.b; }); }

std::vector<Line> ground_parts(const Line& l, float more) {
    if (l.bridges.empty()) return open_parts(l, more);
    Line o = l; for (const Bridge& b : l.bridges) { Bore q; q.a = b.a; q.b = b.b; o.bores.push_back(q); }      // (left out like a tunnel)
    std::sort(o.bores.begin(), o.bores.end(), [](const Bore& a, const Bore& b) { return a.a < b.a; });
    return open_parts(o, more);
}

void draw_bridges(Text& T, const Where& at) {
    for (const Bridge& B : at.l.bridges) {
        const Plan P = plan(at, B);
        for (const float e : { -1.0f, 1.0f }) sides(T, P, e);
        under(T, P);
        shell(P, 8, [&](glm::vec3 a, glm::vec3 b, glm::vec3 c, glm::vec3 d, glm::vec3 n, glm::vec2 ua, glm::vec2 ub, glm::vec2 uc, glm::vec2 ud) {
            const glm::vec2 uv = P.uv(3u, P.a + 14.0f); T.curved("l2.b_stone", { a, n, uv + ua }, { b, n, uv + ub }, { c, n, uv + uc }, { d, n, uv + ud }); });
    }
}

void bridge_triangles(const Line& l, const std::function<glm::vec3(glm::vec3)>& to, std::vector<glm::vec3>& out) {
    if (l.bridges.empty()) return;
    const Where at(l);
    for (const Bridge& B : l.bridges) shell(plan(at, B), 6, [&](glm::vec3 a, glm::vec3 b, glm::vec3 c, glm::vec3 d, glm::vec3 n, glm::vec2, glm::vec2, glm::vec2, glm::vec2) {
        for (int k = 0; k < 2; ++k) { glm::vec3 p = a, q = k ? c : b, r = k ? d : c; const glm::vec3 x = glm::cross(q - p, r - p); if (glm::length(x) < 1e-6f) continue; if (glm::dot(x, n) < 0.0f) std::swap(q, r); for (const glm::vec3& v : { p, q, r }) out.push_back(to ? to(v) : v); } });
}

}  // namespace vibe::sector_roads
