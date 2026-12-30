// A road over a mountain: mountain_way.h.
#include "engine/mountain_way.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <future>
#include <limits>
#include <memory>
#include <queue>

namespace vibe::mountain_way {
namespace {
constexpr double kPi = 3.14159265358979323846;
double smooth(double t) { t = std::clamp(t, 0.0, 1.0); return t * t * (3.0 - 2.0 * t); }

// The land as a map of heights, asked once a point and evened out over some 30 m: what a road levels as it is laid.
struct Map {
    static constexpr int kB = 64;                  // points of a block's side: a block is there once somebody looks into it
    struct Block { float raw[kB * kB], even[kB * kB]; };
    glm::dvec2 lo{0.0}; double g = 10.0; int nx = 0, nz = 0, bx = 0;
    const std::function<double(double, double)>* land = nullptr;
    std::vector<std::unique_ptr<Block>> blocks;
    float kernel[13] = {};
    void open(glm::dvec2 a, glm::dvec2 b, const std::function<double(double, double)>& f) {
        lo = a; land = &f; nx = int((b.x - a.x) / g) + 2; nz = int((b.y - a.y) / g) + 2; bx = nx / kB + 1;
        blocks.clear(); blocks.resize(size_t(bx) * size_t(nz / kB + 1));
        float all = 0.0f; for (int i = -6; i <= 6; ++i) all += kernel[i + 6] = float(std::exp(-double(i * i) / (2.0 * 2.8 * 2.8)));
        for (float& k : kernel) k /= all;
    }
    Block& block(int i, int j) {
        std::unique_ptr<Block>& b = blocks[size_t(j / kB) * size_t(bx) + size_t(i / kB)];
        if (!b) { b = std::make_unique<Block>(); for (int k = 0; k < kB * kB; ++k) b->raw[k] = b->even[k] = std::numeric_limits<float>::quiet_NaN(); }
        return *b;
    }
    static size_t in(int i, int j) { return size_t(j % kB) * size_t(kB) + size_t(i % kB); }
    float at(int i, int j) {
        i = std::clamp(i, 0, nx - 1); j = std::clamp(j, 0, nz - 1);
        float& v = block(i, j).raw[in(i, j)];
        if (std::isnan(v)) v = float((*land)(lo.x + g * i, lo.y + g * j));
        return v;
    }
    float evened(int i, int j) {
        i = std::clamp(i, 0, nx - 1); j = std::clamp(j, 0, nz - 1);
        float& v = block(i, j).even[in(i, j)];
        if (std::isnan(v)) { float s = 0.0f; for (int b = -6; b <= 6; ++b) for (int a = -6; a <= 6; ++a) s += kernel[a + 6] * kernel[b + 6] * at(i + a, j + b); v = s; }
        return v;
    }
    template <bool kEven> double sample(glm::dvec2 p) {
        const double x = (p.x - lo.x) / g, z = (p.y - lo.y) / g; const int i = int(std::floor(x)), j = int(std::floor(z)); const double u = x - i, v = z - j;
        const auto h = [&](int a, int b) { return double(kEven ? evened(a, b) : at(a, b)); };
        return (h(i, j) * (1.0 - u) + h(i + 1, j) * u) * (1.0 - v) + (h(i, j + 1) * (1.0 - u) + h(i + 1, j + 1) * u) * v;
    }
};

// A line pulled straight like a spring steel rule: each point is held to where it was (`hold`), and the rule bends as little as it can.
// `stiff`: the length (in points) under which a wiggle disappears. (I + stiff^4 D2'D2) x = p, solved as the band matrix it is.
void stretch(std::vector<glm::dvec2>& p, const std::vector<double>& hold, const std::vector<double>& stiff) {
    const size_t n = p.size(); if (n < 5) return;
    std::vector<double> a = hold, b(n, 0.0), c(n, 0.0), D(n), e(n, 0.0), f(n, 0.0);
    for (size_t k = 1; k + 1 < n; ++k) { const double l = stiff[k] * stiff[k] * stiff[k] * stiff[k]; a[k - 1] += l; a[k] += 4.0 * l; a[k + 1] += l; b[k - 1] -= 2.0 * l; b[k] -= 2.0 * l; c[k - 1] += l; }
    std::vector<glm::dvec2> z(n);
    for (size_t i = 0; i < n; ++i) {
        D[i] = a[i] - (i ? e[i - 1] * e[i - 1] * D[i - 1] : 0.0) - (i > 1 ? f[i - 2] * f[i - 2] * D[i - 2] : 0.0);
        e[i] = (b[i] - (i ? f[i - 1] * D[i - 1] * e[i - 1] : 0.0)) / D[i]; f[i] = c[i] / D[i];
        z[i] = p[i] * hold[i] - (i ? e[i - 1] * z[i - 1] : glm::dvec2(0.0)) - (i > 1 ? f[i - 2] * z[i - 2] : glm::dvec2(0.0));
    }
    for (size_t i = n; i-- > 0;) p[i] = z[i] / D[i] - (i + 1 < n ? e[i] * p[i + 1] : glm::dvec2(0.0)) - (i + 2 < n ? f[i] * p[i + 2] : glm::dvec2(0.0));
}
}  // namespace

std::vector<double> radii(const std::vector<glm::dvec2>& p, int reach) {
    std::vector<double> r(p.size(), 1e9);
    for (int i = reach; i + reach < int(p.size()); ++i) {
        const glm::dvec2 a = p[size_t(i - reach)], b = p[size_t(i)], c = p[size_t(i + reach)];
        const double x = std::abs((b.x - a.x) * (c.y - a.y) - (b.y - a.y) * (c.x - a.x));
        if (x > 1e-6) r[size_t(i)] = glm::distance(a, b) * glm::distance(b, c) * glm::distance(c, a) / (2.0 * x);
    }
    return r;
}

bool find(const Ask& q, Way& out, std::string* error) {
    const auto no = [&](const char* s) { if (error) *error = s; return false; };
    const double L = glm::distance(q.a, q.b), wide = std::max(1500.0, 0.75 * L);      // (a pass far to the side is worth the way to it)

    // ---- 1. which pass: from b over everything (what is left to go from anywhere), on a grid of 50 to 90 m
    const double G = std::clamp(L / 350.0, 50.0, 90.0);
    const glm::dvec2 lo = glm::min(q.a, q.b) - wide;
    const int nx = int((std::abs(q.a.x - q.b.x) + 2.0 * wide) / G) + 1, nz = int((std::abs(q.a.y - q.b.y) + 2.0 * wide) / G) + 1;
    const size_t n = size_t(nx) * size_t(nz);
    const auto at = [&](int i, int j) { return lo + glm::dvec2(double(i), double(j)) * G; };
    const auto id = [&](int i, int j) { return size_t(j) * size_t(nx) + size_t(i); };
    const auto cell = [&](glm::dvec2 p) { return glm::ivec2(std::clamp(int(std::lround((p.x - lo.x) / G)), 0, nx - 1), std::clamp(int(std::lround((p.y - lo.y) / G)), 0, nz - 1)); };
    std::vector<float> H(n); std::vector<uint8_t> bar(n, 0), wet(n, 0);
    const auto rows = [&](int from) { for (int j = from; j < nz; j += 8) for (int i = 0; i < nx; ++i) {
        const glm::dvec2 p = at(i, j); double s = 0.0, least = 1e9;
        for (const glm::dvec2 o : { glm::dvec2(0, 0), glm::dvec2(18, 12), glm::dvec2(-12, 18), glm::dvec2(-6, -22) }) { const double h = q.height(p.x + o.x, p.y + o.y); s += h; least = std::min(least, h); }
        H[id(i, j)] = float(s / 4.0); bar[id(i, j)] = least < q.water || (q.shut && q.shut(p.x, p.y)) ? 1 : 0; wet[id(i, j)] = q.river && q.river(p.x, p.y) > -1e8 ? 1 : 0;
    } };
    { std::vector<std::future<void>> all; for (int k = 0; k < 8; ++k) all.push_back(std::async(std::launch::async, rows, k)); for (auto& f : all) f.get(); }
    static constexpr int kStep16[16][2] = { { 1, 0 }, { -1, 0 }, { 0, 1 }, { 0, -1 }, { 1, 1 }, { 1, -1 }, { -1, 1 }, { -1, -1 }, { 1, 2 }, { 2, 1 }, { -1, 2 }, { -2, 1 }, { 1, -2 }, { 2, -1 }, { -1, -2 }, { -2, -1 } };
    const auto tilt = [&](int i, int j) {
        const double x = (H[id(std::min(i + 1, nx - 1), j)] - H[id(std::max(i - 1, 0), j)]) / (2.0 * G), z = (H[id(i, std::min(j + 1, nz - 1))] - H[id(i, std::max(j - 1, 0))]) / (2.0 * G);
        return std::sqrt(x * x + z * z);
    };
    // THE COUNTRY IT RUNS THROUGH: 0 rolling land, 1 a mountain - by how steep it lies over some 300 m round, not by one hill's side;
    // and a slope that goes on, one way, for more than a road can climb is one too, however even it is
    std::vector<float> wild(n, 0.0f);
    {
        const int r = std::max(1, int(std::lround(150.0 / G))), R = std::max(2, int(std::lround(260.0 / G)));
        for (int j = 0; j < nz; ++j) for (int i = 0; i < nx; ++i) {
            double s = 0.0; int m = 0; for (int v = std::max(j - r, 0); v <= std::min(j + r, nz - 1); ++v) for (int u = std::max(i - r, 0); u <= std::min(i + r, nx - 1); ++u) { s += tilt(u, v); ++m; }
            const int a = std::max(i - R, 0), b = std::min(i + R, nx - 1), c = std::max(j - R, 0), d = std::min(j + R, nz - 1);
            double gx = 0.0, gz = 0.0; for (int v = c; v <= d; ++v) gx += H[id(b, v)] - H[id(a, v)]; for (int u = a; u <= b; ++u) gz += H[id(u, d)] - H[id(u, c)];
            const double on = glm::length(glm::dvec2(gx / ((d - c + 1) * (b - a) * G), gz / ((b - a + 1) * (d - c) * G)));
            wild[id(i, j)] = float(std::max(smooth((s / m - kRolling) / (kSteepLand - kRolling)), smooth((on - kGoesOn) / (kGoesOnUp - kGoesOn))));
        }
    }
    const auto wild_at = [&](glm::dvec2 p) {
        const double x = std::clamp((p.x - lo.x) / G, 0.0, double(nx) - 1.001), z = std::clamp((p.y - lo.y) / G, 0.0, double(nz) - 1.001); const int i = int(x), j = int(z); const double u = x - i, v = z - j;
        return (double(wild[id(i, j)]) * (1 - u) + double(wild[id(i + 1, j)]) * u) * (1 - v) + (double(wild[id(i, j + 1)]) * (1 - u) + double(wild[id(i + 1, j + 1)]) * u) * v;
    };
    // ON TOP OF A HILL OR IN A HOLLOW (kOnTop): what a metre costs there, by how far it lies over the land round it; a mountain's cost what they are
    std::vector<float> view(n, 1.0f);
    {
        std::vector<double> sum(size_t(nx + 1) * size_t(nz + 1), 0.0); const auto su = [&](int i, int j) -> double& { return sum[size_t(j) * size_t(nx + 1) + size_t(i)]; };
        for (int j = 0; j < nz; ++j) for (int i = 0; i < nx; ++i) su(i + 1, j + 1) = su(i, j + 1) + su(i + 1, j) - su(i, j) + double(H[id(i, j)]);
        const int r = std::max(2, int(std::lround(kTopRound / G)));
        for (int j = 0; j < nz; ++j) for (int i = 0; i < nx; ++i) {
            const int a = std::max(i - r, 0), b = std::min(i + r + 1, nx), c = std::max(j - r, 0), d = std::min(j + r + 1, nz);
            const double over = double(H[id(i, j)]) - (su(b, d) - su(a, d) - su(b, c) + su(a, c)) / double((b - a) * (d - c));
            view[id(i, j)] = float(1.0 - kOnTop * std::clamp(over / kTopHigh, -1.0, 1.0) * (1.0 - double(wild[id(i, j)])));
        }
    }
    const auto view_at = [&](glm::dvec2 p) {
        const double x = std::clamp((p.x - lo.x) / G, 0.0, double(nx) - 1.001), z = std::clamp((p.y - lo.y) / G, 0.0, double(nz) - 1.001); const int i = int(x), j = int(z); const double u = x - i, v = z - j;
        return (double(view[id(i, j)]) * (1 - u) + double(view[id(i + 1, j)]) * u) * (1 - v) + (double(view[id(i, j + 1)]) * (1 - u) + double(view[id(i + 1, j + 1)]) * u) * v;
    };
    const auto river = [&](glm::dvec2 p) { return q.river ? q.river(p.x, p.y) : -1e9; };
    // (what is left to go from anywhere to b; `dear`: how many times over a cell costs)
    struct Coarse { std::vector<float> left; std::vector<uint32_t> next; };      // (next: the cell after it on the way to b)
    const auto coarse = [&](const std::vector<float>& dear) {
    Coarse out_c; out_c.left.assign(n, 1e30f); out_c.next.assign(n, 0xffffffffu);
    std::vector<float>& left = out_c.left;
    {
        using Q = std::pair<float, uint32_t>;
        std::priority_queue<Q, std::vector<Q>, std::greater<Q>> open;
        std::vector<uint8_t> done(n, 0);
        const glm::ivec2 b = cell(q.b); left[id(b.x, b.y)] = 0.0f; open.push({ 0.0f, uint32_t(id(b.x, b.y)) }); 
        while (!open.empty()) {
            const uint32_t k = open.top().second; open.pop();
            if (done[k]) continue;
            done[k] = 1;
            const int i = int(k % uint32_t(nx)), j = int(k / uint32_t(nx));
            for (const auto& d : kStep16) {
                const int u = i + d[0], v = j + d[1];
                if (u < 0 || v < 0 || u >= nx || v >= nz || done[id(u, v)] || bar[id(u, v)]) continue;
                const double len = G * std::sqrt(double(d[0] * d[0] + d[1] * d[1])), dh = std::abs(double(H[id(u, v)]) - double(H[k])), t = tilt(u, v) / 0.5;
                const float c = left[k] + float(std::max(len, dh / kGrade) * (1.0 + 0.7 * std::min(t * t, 6.0)) * double(dear[id(u, v)]) * double(view[id(u, v)])) + (wet[id(u, v)] && !wet[k] ? float(kBridgeOnce) : 0.0f);
                if (c < left[id(u, v)]) { left[id(u, v)] = c; out_c.next[id(u, v)] = k; open.push({ c, uint32_t(id(u, v)) }); }
            }
            // (through the mountain: the land rises before it, and comes down to where it comes out)
            for (const auto& d : kStep16) {
                const double unit = G * std::sqrt(double(d[0] * d[0] + d[1] * d[1])), h0 = double(H[k]);
                double least = 1e9;
                for (int q2 = 1; double(q2) * unit <= kLongest; ++q2) {
                    const int u = i + q2 * d[0], v = j + q2 * d[1];
                    if (u < 0 || v < 0 || u >= nx || v >= nz) break;
                    const double h = double(H[id(u, v)]), len = double(q2) * unit;
                    if (q2 == 1 && h < h0 + 0.15 * unit) break;
                    if (q2 > 1 && !done[id(u, v)] && !bar[id(u, v)] && (h - h0) / len < least && std::abs(h - h0) < 0.04 * len) {
                        const float c = left[k] + float((kTunnelOnce + kTunnel * len + std::abs(h - h0) / kGrade) * std::max(1.0, 0.5 * double(dear[id(u, v)])));
                        if (c < left[id(u, v)]) { left[id(u, v)] = c; out_c.next[id(u, v)] = k; open.push({ c, uint32_t(id(u, v)) }); }
                    }
                    least = std::min(least, (h - kCover - 6.0 - h0) / len);
                }
            }
        }
    }
    return out_c;
    };
    const auto walk = [&](const Coarse& w) {
        std::vector<glm::ivec2> v; const glm::ivec2 a = cell(q.a);
        for (uint32_t k = uint32_t(id(a.x, a.y)); k != 0xffffffffu && v.size() < n; k = w.next[k]) v.push_back({ int(k % uint32_t(nx)), int(k / uint32_t(nx)) });
        return v;
    };
    // several of them, each over another pass (the ones before it made dear round their highest part): the line is worked out over each,
    // and the best is taken - what a pass is worth shows only when a road has been laid over it
    std::vector<std::vector<float>> lefts; std::vector<std::vector<glm::ivec2>> walks;
    {
        std::vector<float> dear(n, 1.0f); const double ends = std::max(q.ya, q.yb);
        for (int k = 0; k < kPasses; ++k) {
            const Coarse w = coarse(dear); std::vector<float> l = w.left; const glm::ivec2 a = cell(q.a);
            if (l[id(a.x, a.y)] > 1e29f) { if (!k) return no("no way over dry land between the two"); break; }
            const std::vector<glm::ivec2> v = walk(w);
            double top = -1e9; for (const glm::ivec2& c : v) top = std::max(top, double(H[id(c.x, c.y)]));
            if (k && top < ends + 60.0) break;
            lefts.push_back(std::move(l)); walks.push_back(v);
            if (top < ends + 60.0) break;
            std::vector<uint8_t> seen(n, 0); const int r = int(std::ceil(2600.0 / G));
            for (const glm::ivec2& c : v) if (double(H[id(c.x, c.y)]) > ends + 0.5 * (top - ends))
                for (int j = std::max(c.y - r, 0); j <= std::min(c.y + r, nz - 1); ++j) for (int i = std::max(c.x - r, 0); i <= std::min(c.x + r, nx - 1); ++i)
                    if (!seen[id(i, j)] && (i - c.x) * (i - c.x) + (j - c.y) * (j - c.y) <= r * r) { seen[id(i, j)] = 1; dear[id(i, j)] *= 2.4f; }
        }
        // (what is left to go is the true cost for all of them: the first)
        for (size_t k = 1; k < lefts.size(); ++k) lefts[k] = lefts[0];
    }
    // ---- 2. the line over one of them
    struct Line { std::vector<glm::dvec3> way; double cost = 1e30; };      // (x, z, its height)
    const auto line = [&](const std::vector<float>& left, const std::vector<glm::ivec2>& cells_of) {
    Line result;
    Map M; M.open(glm::min(q.a, q.b) - wide - 100.0, glm::max(q.a, q.b) + wide + 100.0, q.height);      // (its own: several are worked out at once)
    std::vector<uint8_t> beside(n, 0);
    for (const glm::ivec2 c : cells_of) {
        const int r = int(std::ceil(kBeside / G));
        for (int j = std::max(c.y - r, 0); j <= std::min(c.y + r, nz - 1); ++j) for (int i = std::max(c.x - r, 0); i <= std::min(c.x + r, nx - 1); ++i) if ((i - c.x) * (i - c.x) + (j - c.y) * (j - c.y) <= r * r) beside[id(i, j)] = 1;
    }

    // poses (where, which way) in cells of 16 m and 10 degrees
    constexpr double C = 16.0, kFast = 22.0; constexpr int kTurns = 36;
    const int fx = int(double(nx - 1) * G / C) + 1, fz = int(double(nz - 1) * G / C) + 1;
    std::vector<int32_t> own(size_t(fx) * size_t(fz), -1); int32_t cells = 0;
    for (int j = 0; j < fz; ++j) for (int i = 0; i < fx; ++i) { const glm::ivec2 c = cell(lo + glm::dvec2(i + 0.5, j + 0.5) * C); if (beside[id(c.x, c.y)]) own[size_t(j) * size_t(fx) + size_t(i)] = -2; }
    struct Node { float cost = 1e30f, x = 0, z = 0, th = 0, y = 0; int32_t from = -1; float bore = 0, bore_k = 0; int8_t arc = 0; uint8_t done = 0, bores = 0; };      // (bore: so many metres through the mountain, bore_k: in that curve)
    std::vector<Node> N; N.reserve(size_t(1) << 20);      // (a cell gets its headings when somebody comes there)
    static constexpr struct { double r, len; } kArcs[] = { { 0.0, 30.0 }, { 420.0, 30.0 }, { 200.0, 30.0 }, { 110.0, 30.0 }, { 62.0, 28.0 }, { 36.0, 26.0 }, { 23.0, 24.0 }, { kTightest, 23.6 } };
    constexpr int kA = int(sizeof(kArcs) / sizeof(kArcs[0]));
    const auto state = [&](double x, double z, double th) -> int64_t {
        const int i = int(std::floor((x - lo.x) / C)), j = int(std::floor((z - lo.y) / C));
        if (i < 0 || j < 0 || i >= fx || j >= fz) return -1;
        int32_t& c = own[size_t(j) * size_t(fx) + size_t(i)]; if (c == -1) return -1;
        if (c == -2) { c = cells++; N.resize(N.size() + size_t(kTurns)); }
        int t = int(std::floor(th / (2.0 * kPi) * kTurns + 0.5)) % kTurns; if (t < 0) t += kTurns;
        return int64_t(c) * kTurns + t;
    };
    const auto togo = [&](glm::dvec2 p) {      // (between the coarse map's points)
        const double x = (p.x - lo.x) / G, z = (p.y - lo.y) / G; const int i = std::clamp(int(x), 0, nx - 2), j = std::clamp(int(z), 0, nz - 2); const double u = x - i, v = z - j;
        const double a = left[id(i, j)], b = left[id(i + 1, j)], c = left[id(i, j + 1)], d = left[id(i + 1, j + 1)], least = std::min({ a, b, c, d });
        if (std::max({ a, b, c, d }) > 1e29) return least;
        return (a * (1 - u) + b * u) * (1 - v) + (c * (1 - u) + d * u) * v;
    };
    // where an arc of curvature k takes a pose in `s` metres
    const auto along = [](glm::dvec2 p, double th, double k, double s) {
        if (std::abs(k) < 1e-9) return p + glm::dvec2(std::cos(th), std::sin(th)) * s;
        return p + glm::dvec2(std::sin(th + k * s) - std::sin(th), std::cos(th) - std::cos(th + k * s)) / k;
    };
    const auto bend_of = [&](int arc) { return arc == 0 ? 0.0 : (arc < 0 ? -1.0 : 1.0) / kArcs[std::abs(arc)].r; };
    using Q = std::pair<float, int64_t>;
    std::priority_queue<Q, std::vector<Q>, std::greater<Q>> open;
    const double lead = 40.0;                      // (straight on out of the road it leaves)
    const glm::dvec2 A = q.a + q.da * lead, B = q.b + q.db * lead;
    const double want = std::atan2(-q.db.y, -q.db.x);
    const int64_t first = state(A.x, A.y, std::atan2(q.da.y, q.da.x));
    if (first < 0) return result;
    N[size_t(first)] = { 0.0f, float(A.x), float(A.y), float(std::atan2(q.da.y, q.da.x)), float(q.ya), -1, 0, 0, 0, 0, 0 };
    open.push({ 0.0f, first });
    int64_t last = -1;
    while (!open.empty()) {
        const int64_t k = open.top().second; open.pop();
        if (N[size_t(k)].done) continue;
        N[size_t(k)].done = 1;
        const Node c = N[size_t(k)];
        const glm::dvec2 p(c.x, c.z); const double th = c.th;
        if (glm::distance(p, B) < 26.0) { double d = std::fmod(std::abs(th - want), 2.0 * kPi); d = std::min(d, 2.0 * kPi - d); if (d < 0.35) { last = k; break; } }
        const double y0 = c.y, k0 = bend_of(c.arc);
        // (where it has been the last kilometre: it neither crosses itself nor comes back so close that no bank fits between)
        int been = 0; glm::dvec2 trail[40];
        for (int32_t u = c.from, k1 = 0; u >= 0 && been < 40; u = N[size_t(u)].from) if (++k1 >= 4) trail[been++] = { N[size_t(u)].x, N[size_t(u)].z };
        const bool out_of_a = glm::distance(p, q.a) < 140.0, into_b = glm::distance(p, q.b) < 140.0;
        const double tame = 1.0 - wild_at(p);
        for (int a = -(kA - 1); a < kA; ++a) {
            const double bend = bend_of(a), len = kArcs[std::abs(a)].len, r = a ? kArcs[std::abs(a)].r : 1e9;
            const glm::dvec2 e = along(p, th, bend, len); const double t1 = th + bend * len;
            const int64_t s = state(e.x, e.y, t1);
            if (s < 0 || s == k || N[size_t(s)].done) continue;
            if (r < kTightLow && !out_of_a && !into_b && tame > 0.5) continue;      // (no hairpin in a meadow)
            { bool close = false; const glm::dvec2 mid = along(p, th, bend, 0.5 * len); for (int u = 0; u < been && !close; ++u) { const glm::dvec2 a1 = trail[u] - e, a2 = trail[u] - mid; close = glm::dot(a1, a1) < kApart * kApart || glm::dot(a2, a2) < kApart * kApart; } if (close) continue; }
            const double raw = M.sample<false>(e);
            if (raw < q.water || M.sample<false>(along(p, th, bend, 0.5 * len)) < q.water || (q.shut && !out_of_a && !into_b && q.shut(e.x, e.y))) continue;
            // (its height goes with it: after the land as fast as a road may climb. What it lags behind has to be dug or banked, and far behind it cannot be)
            const double h1 = M.sample<true>(e), may = (r < 40.0 ? kSteepBend : kGrade) * len, y1 = std::clamp(h1, y0 - may, y0 + may), off = std::abs(h1 - y1), g = std::abs(y1 - y0) / (kGrade * len);
            if (off > kDeepest) continue;
            const glm::dvec2 m = along(p, th, bend, 0.5 * len), dir(std::cos(th + 0.5 * bend * len), std::sin(th + 0.5 * bend * len)), side(-dir.y, dir.x);
            const double across = (M.sample<false>(m + side * 14.0) - M.sample<false>(m - side * 14.0)) / 28.0, t = std::abs(across) / 0.45, lump = std::abs(raw - h1) / 4.0;
            if (river(e) > -1e8 || river(m) > -1e8) continue;      // (not in the river: a bridge, below)
            const double v = std::min(kFast, std::sqrt(2.6 * r)), swing = std::abs(bend - k0), dig = std::max(off - 2.5 * tame, 0.0);      // (in rolling land it goes through a small rise, not round it)
            const double roll = 1.0 - kWave * tame * std::max(0.0, 4.0 * g * (1.0 - g));      // (in rolling land an even climb or descent is no burden: it is what makes the road)
            double w = len * view_at(m) * roll * (kFast / v) * (1.0 + 0.35 * g * g + 0.8 * std::min(t * t, 9.0) + 0.35 * std::min(lump * lump, 6.0) + dig * dig / 5.0);
            w += kTurn * tame * std::abs(bend) * len + 380.0 * swing + (r < 40.0 ? kTurnBack : 0.0) + (bend * k0 < 0.0 ? 5.0 : 0.0);      // (from one bend straight into another: no road is laid so where it need not)
            const float f = c.cost + float(w);
            Node& o = N[size_t(s)];
            if (f < o.cost) { o.bore = 0.0f; o.bores = c.bores; o.cost = f; o.x = float(e.x); o.z = float(e.y); o.th = float(std::remainder(t1, 2.0 * kPi)); o.y = float(y1); o.from = int32_t(k); o.arc = int8_t(a); open.push({ f + float(0.95 * togo(e)), s }); }
        }
        // OVER A RIVER: straight across, from firm land to firm land, some metres over the water
        if (q.river && !out_of_a && !into_b) {
            const glm::dvec2 on(std::cos(th), std::sin(th)); double in = -1.0, to = -1.0, level = -1e9;
            for (double d = 5.0; d < kBridgeLongest + 80.0; d += 5.0) {
                const double w = river(p + on * d);
                if (w > -1e8) { if (in < 0.0) in = d; to = d; level = std::max(level, w); } else if (in < 0.0 ? d > 55.0 : d > to + 20.0) break;
            }
            if (in >= 15.0 && to - in <= kBridgeLongest) {
                const double len = to + 30.0; const glm::dvec2 e = p + on * len; const int64_t s = state(e.x, e.y, th); const double h1 = M.sample<true>(e), y1 = std::max(std::clamp(h1, y0 - 0.05 * len, y0 + 0.05 * len), level + kOverWater - 1.5);
                if (s >= 0 && s != k && !N[size_t(s)].done && river(e) < -1e8 && std::abs(h1 - y1) < kDeepest && !(q.shut && q.shut(e.x, e.y))) {
                    const double up = std::max(level + kOverWater - y0, 0.0), off = std::abs(h1 - y1);
                    const float f = c.cost + float(kBridgeOnce + kBridge * (to - in) + len + 8.0 * up * up + 4.0 * off * off + 380.0 * std::abs(k0));
                    Node& o = N[size_t(s)];
                    if (f < o.cost) { o.cost = f; o.x = float(e.x); o.z = float(e.y); o.th = float(std::remainder(th, 2.0 * kPi)); o.y = float(y1); o.from = int32_t(k); o.arc = 0; o.bore = float(len); o.bores = c.bores; o.bore_k = 0.0f; open.push({ f + float(0.95 * togo(e)), s }); }
                }
            }
        }
        // INTO THE MOUNTAIN: the land rises before it by more than a cutting is deep
        const glm::dvec2 ahead(std::cos(th), std::sin(th));
        if (out_of_a || into_b || M.sample<true>(p + ahead * 45.0) < y0 + 8.0 || std::abs(M.sample<true>(p) - y0) > 5.0) continue;
        for (const double bk : { 0.0, 1.0 / 700.0, -1.0 / 700.0 }) for (const double bg : { 0.0, 0.035, -0.035 }) {
            double in = -1.0, dug = 0.0, to = -1.0, bored = 0.0;
            for (double d = 15.0; d < kLongest + 150.0; d += 15.0) {
                const glm::dvec2 e = along(p, th, bk, d); const double over = M.sample<true>(e) - (y0 + bg * d);
                if (in < 0.0) { if (over >= kCover + 1.0) in = d; else if (d > 60.0 || over < -3.0) break; dug += over * over; continue; }
                if (d - in > kLongest) break;
                if (over >= kCover + 1.0) continue;
                bored = d - in;
                for (double d2 = d; d2 <= d + 60.0; d2 += 15.0) { const double o2 = M.sample<true>(along(p, th, bk, d2)) - (y0 + bg * d2); dug += o2 * o2; if (o2 < -6.0) break; if (o2 < 3.0) { to = d2; break; } }
                break;
            }
            if (to < 0.0 || bored < kShortest) continue;
            const glm::dvec2 e = along(p, th, bk, to); const double t1 = th + bk * to;
            const int64_t s = state(e.x, e.y, t1);
            if (s < 0 || s == k || N[size_t(s)].done || M.sample<false>(e) < q.water || (q.shut && q.shut(e.x, e.y))) continue;
            bool close = false;
            for (double d = 30.0; d <= to && !close; d += 30.0) { const glm::dvec2 m = along(p, th, bk, d); for (int u = 0; u < been && !close; ++u) { const glm::dvec2 a1 = trail[u] - m; close = glm::dot(a1, a1) < kApart * kApart; } }
            if (close) continue;
            const float f = c.cost + float(kTunnelOnce * (1.0 + 2.0 * double(c.bores)) + kTunnel * bored + (to - bored) + 1.2 * dug + 380.0 * std::abs(k0));
            Node& o = N[size_t(s)];
            if (f < o.cost) { o.cost = f; o.x = float(e.x); o.z = float(e.y); o.th = float(std::remainder(t1, 2.0 * kPi)); o.y = float(y0 + bg * to); o.from = int32_t(k); o.arc = 0; o.bore = float(to); o.bores = uint8_t(std::min(int(c.bores) + 1, 200)); o.bore_k = float(bk); open.push({ f + float(0.95 * togo(e)), s }); }
        }
    }
    if (last < 0) return result;
    result.cost = N[size_t(last)].cost;
    std::vector<glm::dvec3>& way = result.way;
    {
        std::vector<int64_t> v; for (int64_t k = last; k >= 0; k = N[size_t(k)].from) v.push_back(k);
        std::reverse(v.begin(), v.end());
        for (double s = 0.0; s < lead - 1.0; s += 5.0) way.push_back(glm::dvec3(q.a + q.da * s, q.ya));
        way.push_back(glm::dvec3(A, q.ya));
        for (size_t i = 1; i < v.size(); ++i) {
            const Node& f = N[size_t(v[i - 1])]; const Node& t = N[size_t(v[i])]; const double bend = t.bore > 0.0f ? double(t.bore_k) : bend_of(t.arc), len = t.bore > 0.0f ? double(t.bore) : kArcs[std::abs(int(t.arc))].len; const int m = int(std::lround(len / 5.0));
            for (int j = 1; j <= m; ++j) way.push_back(glm::dvec3(along({ f.x, f.z }, f.th, bend, len * j / m), glm::mix(double(f.y), double(t.y), double(j) / m)));
        }
        // (into b: from some 50 m before where the search stopped, in one curve)
        for (int i = 0; i < 10 && way.size() > 12; ++i) way.pop_back();
        const double y0 = way.back().z; const glm::dvec2 p0(way.back()), m0 = glm::normalize(p0 - glm::dvec2(way[way.size() - 2])); const double D = glm::distance(p0, q.b);
        const int m = std::max(4, int(D / 5.0));
        for (int i = 1; i <= m; ++i) { const double u = double(i) / m, u2 = u * u, u3 = u2 * u; way.push_back(glm::dvec3(p0 * (2 * u3 - 3 * u2 + 1) + m0 * (D * (u3 - 2 * u2 + u)) + q.b * (3 * u2 - 2 * u3) - q.db * (D * (u3 - u2)), glm::mix(y0, q.yb, u))); }
    }
    return result;
    };
    std::vector<glm::dvec3> way;
    {
        std::vector<std::future<Line>> all;
        for (size_t k = 0; k < walks.size(); ++k) all.push_back(std::async(std::launch::async, line, std::cref(lefts[k]), std::cref(walks[k])));
        double least = 1e29;
        for (size_t k = 0; k < all.size(); ++k) { Line l = all[k].get(); double top = -1e9; for (const glm::ivec2& c : walks[k]) top = std::max(top, double(H[id(c.x, c.y)])); out.tried.push_back({ top, l.cost }); if (l.cost < least) { least = l.cost; way = std::move(l.way); } }
        if (way.empty()) return no("no way for a road between the two: too steep, or shut in");
    }
    const std::vector<Way::Pass> tried = std::move(out.tried);
    // evened out: a road goes into a bend little by little
    const auto lay = [](const std::vector<glm::dvec3>& v, double step) {
        std::vector<double> s(v.size(), 0.0); for (size_t i = 1; i < v.size(); ++i) s[i] = s[i - 1] + glm::distance(glm::dvec2(v[i]), glm::dvec2(v[i - 1]));
        const int m = std::max(2, int(std::lround(s.back() / step))); std::vector<glm::dvec3> o; size_t k = 0;
        for (int i = 0; i <= m; ++i) { const double u = s.back() * i / m; while (k + 2 < v.size() && s[k + 1] < u) ++k; const double d = s[k + 1] - s[k]; o.push_back(glm::mix(v[k], v[k + 1], d > 1e-9 ? std::clamp((u - s[k]) / d, 0.0, 1.0) : 0.0)); }
        return o;
    };
    std::vector<glm::dvec3> planned = lay(way, 4.0);
    for (int pass = 0; pass < 7; ++pass) { std::vector<glm::dvec3>& p = planned; std::vector<glm::dvec3> t = p; for (size_t i = 2; i + 2 < p.size(); ++i) t[i] = 0.25 * p[i - 1] + 0.5 * p[i] + 0.25 * p[i + 1]; p = std::move(t); }
    planned = lay(planned, kStep);
    std::vector<glm::dvec2> p; std::vector<double> s, land, y, most, R, water; size_t m = 0;
    for (int round = 0; round <= kAside; ++round) {
    if (round) {
        // MOVED SIDEWAYS: to where the land lies at the road's height, a little at a time; not in its tunnel, not at its ends, and no bend gets sharper than a hairpin.
        // AND PULLED STRAIGHT (2026-12-29, the owner: "the road is making bends which are too much for a road like this ... only at steep mountains"): as
        // straight as its cuttings and banks allow. In rolling land a rise of a few metres is dug through; on a mountain's side the same metres are soon
        // reached, and there it goes on following the slope. A hairpin stays as it is.
        std::vector<double> tame(m), clear2(m, 1e9), turn(m, 0.0), band(m);
        for (size_t i = 0; i < m; ++i) { tame[i] = 1.0 - wild_at(p[i]); band[i] = glm::mix(kBandHigh, kBandLow, tame[i]); }
        for (size_t i = 0; i < m;) { if (water[i] < -1e8) { ++i; continue; } size_t j = i; while (j + 1 < m && water[j + 1] > -1e8) ++j; for (size_t k = 0; k < m; ++k) clear2[k] = std::min(clear2[k], std::max({ 0.0, s[i] - s[k], s[k] - s[j] })); i = j + 1; }
        { std::vector<double> sum(m + 1, 0.0); for (size_t i = 0; i < m; ++i) { double t = 0.0; if (i && i + 1 < m) { const glm::dvec2 a = p[i] - p[i - 1], b = p[i + 1] - p[i]; t = std::atan2(a.x * b.y - a.y * b.x, glm::dot(a, b)); } sum[i + 1] = sum[i] + t; }
          const size_t w = size_t(35.0 / kStep); for (size_t i = 0; i < m; ++i) turn[i] = std::abs(sum[std::min(i + w, m)] - sum[i >= w ? i - w : 0]); }
        std::vector<double> by(m, 0.0);
        // (nor before its mouths: a road goes straight at its tunnel and straight in. `clear`: metres to the nearest one)
        std::vector<double> clear(m, 1e9);
        for (size_t i = 0; i < m;) {
            if (land[i] - y[i] <= kCover) { ++i; continue; }
            size_t j = i; for (size_t k = i; k < m && k <= j + size_t(24.0 / kStep); ++k) if (land[k] - y[k] > kCover) j = k;
            if (s[j] - s[i] >= kShortest) for (size_t k = 0; k < m; ++k) clear[k] = std::min(clear[k], std::max({ 0.0, s[i] - s[k], s[k] - s[j] }));
            i = j + 1;
        }
        for (size_t i = 0; i < m; ++i) {
            const double off = land[i] - y[i], end = std::min(s[i], s[m - 1] - s[i]);
            if (std::abs(off) < band[i] || (off > kCover + 6.0 && clear[i] <= 0.0) || end < 70.0) continue;
            const glm::dvec2 d = glm::normalize(p[std::min(i + 1, m - 1)] - p[i ? i - 1 : 0]), side(-d.y, d.x);
            const double g = (q.height(p[i].x + side.x * 10.0, p[i].y + side.y * 10.0) - q.height(p[i].x - side.x * 10.0, p[i].y - side.y * 10.0)) / 20.0;
            if (std::abs(g) > 0.10 - 0.07 * tame[i]) { const double much = 4.0 + 5.0 * tame[i]; by[i] = std::clamp(-(off - std::copysign(0.7 * band[i], off)) / g * 0.35, -much, much) * (R[i] < 30.0 ? 0.4 : 1.0) * smooth((clear[i] - kStraightIn) / 70.0) * smooth((clear2[i] - 20.0) / 70.0); }
        }
        const auto even = [&](std::vector<double>& v, int passes) { for (int pass = 0; pass < passes; ++pass) { std::vector<double> t = v; for (size_t i = 1; i + 1 < m; ++i) t[i] = 0.25 * v[i - 1] + 0.5 * v[i] + 0.25 * v[i + 1]; v = std::move(t); } };
        even(by, 30);
        { std::vector<double> wide = by; even(wide, 900); for (size_t i = 0; i < m; ++i) by[i] = glm::mix(by[i], wide[i], tame[i]); }      // (in rolling land a long stretch of it moves at once: no kink)
        std::vector<glm::dvec3> n3(m);
        for (size_t i = 0; i < m; ++i) {
            const glm::dvec2 d = glm::normalize(p[std::min(i + 1, m - 1)] - p[i ? i - 1 : 0]), side(-d.y, d.x), at2 = p[i] + side * by[i] * 1.6;
            const bool shut = std::abs(by[i]) > 0.05 && q.shut && q.shut(at2.x, at2.y) && !q.shut(p[i].x, p[i].y);
            n3[i] = glm::dvec3(shut ? p[i] : at2, y[i]);
        }
        {
            std::vector<double> deep(m, 0.0), hold(m, 1.0), stiff(m); std::vector<glm::dvec2> rule(m);
            const size_t w = size_t(60.0 / kStep);
            for (size_t i = 0; i < m; ++i) if (const double over = std::abs(land[i] - y[i]) - band[i]; over > 0.0 && clear[i] > 0.0 && clear2[i] > 25.0) for (size_t j = i >= w ? i - w : 0; j <= std::min(i + w, m - 1); ++j) deep[j] = std::max(deep[j], over);
            for (size_t i = 0; i < m; ++i) {
                const double loose = glm::mix(1.0, glm::mix(0.12, 0.40, tame[i]), smooth(deep[i] / glm::mix(3.0, 4.0, tame[i])));
                stiff[i] = std::max(2.0, glm::mix(kStiffHigh, kStiffLow, tame[i]) * loose * glm::mix(1.0, 0.2, (1.0 - tame[i]) * smooth((turn[i] - 1.3) / 0.8)) / kStep);
                if (clear2[i] < 90.0) stiff[i] = std::max(stiff[i], 110.0 / kStep);      // (a bridge is straight)
                if (clear2[i] < 18.0) hold[i] = 1e5;                                      // (and stays where it crosses: it was laid square to the river there)
                if (clear[i] <= 0.0) hold[i] = 30.0;                                       // (a tunnel stays where it is)
                if (i < 12 || i + 12 >= m) hold[i] = 1e7;
                rule[i] = glm::dvec2(n3[i]);
            }
            for (int pass = 0; pass < 60; ++pass) { std::vector<double> t = stiff; for (size_t i = 1; i + 1 < m; ++i) t[i] = 0.25 * stiff[i - 1] + 0.5 * stiff[i] + 0.25 * stiff[i + 1]; stiff = std::move(t); }
            stretch(rule, hold, stiff);
            for (size_t i = 0; i < m; ++i) n3[i] = glm::dvec3(rule[i], y[i]);
        }
        for (int pass = 0; pass < 3; ++pass) { std::vector<glm::dvec3> t = n3; for (size_t i = 2; i + 2 < m; ++i) if (R[i] > 26.0) t[i] = 0.25 * n3[i - 1] + 0.5 * n3[i] + 0.25 * n3[i + 1]; n3 = std::move(t); }
        // (where that made a bend too sharp, or brought it onto somebody's land or into a river, it stays as it was there and thereabouts; looked at again until there is none)
        const auto astray = [&](size_t i, glm::dvec2 to) {
            if (glm::distance(to, p[i]) < 0.02) return false;
            return (q.shut && q.shut(to.x, to.y) && !q.shut(p[i].x, p[i].y)) || (clear2[i] > 25.0 && river(to) > -1e8 && water[i] < -1e8) || (q.height(to.x, to.y) < q.water && land[i] > q.water);
        };
        std::vector<double> keep(m, 0.0); std::vector<glm::dvec3> moved = n3; std::vector<glm::dvec2> flat2(m);
        for (const int wide : { 14, 20, 28, 40, 60, 90, 130 }) {
            for (size_t i = 0; i < m; ++i) { n3[i] = glm::mix(moved[i], glm::dvec3(p[i], y[i]), keep[i]); flat2[i] = glm::dvec2(n3[i]); }
            const std::vector<double> R2 = radii(flat2, 3); bool any = false;
            for (size_t i = 0; i < m; ++i) if ((R2[i] < kTightest - 0.3 && R2[i] < R[i] - 0.05) || (keep[i] < 0.999 && (i % 4) == 0 && astray(i, flat2[i]))) { any = true; for (size_t j = i >= size_t(wide) ? i - size_t(wide) : 0; j <= std::min(i + size_t(wide), m - 1); ++j) keep[j] = std::max(keep[j], 1.0 - smooth((std::abs(double(j) - double(i)) / double(wide) - 0.35) / 0.65)); }
            if (!any) break;
        }
        planned = lay(n3, kStep);
    }
    p.clear(); for (const glm::dvec3& v : planned) p.push_back(glm::dvec2(v));
    // (laid out anew it has small kinks: evened out without its bends getting any wider or tighter - a step in, a slightly longer one out)
    for (int pass = 0; pass < 24; ++pass) {
        const double k = pass % 2 ? -0.52 : 0.50; std::vector<glm::dvec2> t = p;
        for (size_t i = 3; i + 3 < p.size(); ++i) t[i] = p[i] + k * (0.5 * (p[i - 1] + p[i + 1]) - p[i]);
        p = std::move(t);
    }

    // ---- 3. its heights
    m = p.size();
    s.assign(m, 0.0); land.assign(m, 0.0); y.assign(m, 0.0); most.assign(m, kSteep); water.assign(m, -1e9);
    for (size_t i = 1; i < m; ++i) s[i] = s[i - 1] + glm::distance(p[i], p[i - 1]);
    R = radii(p, 3);
    for (size_t i = 0; i < m; ++i) {
        const glm::dvec2 d = glm::normalize(p[std::min(i + 1, m - 1)] - p[i ? i - 1 : 0]), side(-d.y, d.x);
        land[i] = (q.height(p[i].x, p[i].y) + q.height(p[i].x + side.x * q.half, p[i].y + side.y * q.half) + q.height(p[i].x - side.x * q.half, p[i].y - side.y * q.half)) / 3.0;
        water[i] = river(p[i]);
        if (R[i] < 35.0) for (size_t j = i >= 5 ? i - 5 : 0; j <= std::min(i + 5, m - 1); ++j) most[j] = kSteepBend;
    }
    const auto blur = [&](std::vector<double>& v, double sigma) {      // (the ends are held by who asks)
        const int r = int(std::ceil(2.5 * sigma / kStep)); std::vector<double> k(size_t(2 * r + 1)), o(m);
        for (int i = -r; i <= r; ++i) k[size_t(i + r)] = std::exp(-0.5 * (i * kStep / sigma) * (i * kStep / sigma));
        for (int i = 0; i < int(m); ++i) { double a = 0.0, b = 0.0; for (int j = std::max(-r, -i); j <= std::min(r, int(m) - 1 - i); ++j) { a += k[size_t(j + r)] * v[size_t(i + j)]; b += k[size_t(j + r)]; } o[size_t(i)] = a / b; }
        v = std::move(o);
    };
    const auto ends = [&](std::vector<double>& v) {      // (at the heights of the roads it joins, level for its first metres, and no steeper away from them than it may be)
        std::vector<double> a(m, 0.0), b(m, 0.0); const double flat_for = 14.0;
        for (size_t i = 1; i < m; ++i) a[i] = a[i - 1] + (s[i] <= flat_for ? 0.0 : most[i] * smooth((s[i] - flat_for) / 40.0 + 0.1) * (s[i] - s[i - 1]));
        for (size_t i = m - 1; i-- > 0;) b[i] = b[i + 1] + (s[m - 1] - s[i] <= flat_for ? 0.0 : most[i] * smooth((s[m - 1] - s[i] - flat_for) / 40.0 + 0.1) * (s[i + 1] - s[i]));
        for (size_t i = 0; i < m; ++i) v[i] = std::clamp(std::clamp(v[i], q.ya - a[i], q.ya + a[i]), q.yb - b[i], q.yb + b[i]);
    };
    // (so high over a river that a bridge fits, and up to that no steeper than 4 in 100)
    std::vector<double> least(m, -1e9);
    for (size_t i = 0; i < m; ++i) if (water[i] > -1e8) for (size_t j = i >= 100 ? i - 100 : 0; j <= std::min(i + 100, m - 1); ++j) least[j] = std::max(least[j], water[i] + kOverWater - 0.04 * std::max(std::abs(s[j] - s[i]) - 12.0, 0.0));
    // (what the search had it at, or the land where that is about the same: through the mountain the land says nothing)
    const auto heights = [&] {
    for (size_t i = 0; i < m; ++i) y[i] = water[i] > -1e8 ? std::max(planned[i].z, least[i]) : land[i] - planned[i].z > kCover ? planned[i].z : planned[i].z + std::clamp(land[i] - planned[i].z, -4.0, 4.0);
    blur(y, 22.0);
    for (int pass = 0; pass < 24; ++pass) {
        std::vector<double> l = y, h = y;
        for (size_t i = 1; i < m; ++i) { const double d = most[i] * (s[i] - s[i - 1]); l[i] = std::min(l[i], l[i - 1] + d); h[i] = std::max(h[i], h[i - 1] - d); }
        for (size_t i = m - 1; i-- > 0;) { const double d = most[i + 1] * (s[i + 1] - s[i]); l[i] = std::min(l[i], l[i + 1] + d); h[i] = std::max(h[i], h[i + 1] - d); }
        for (size_t i = 0; i < m; ++i) y[i] = std::max(0.5 * (l[i] + h[i]), least[i]);
        ends(y); blur(y, pass < 23 ? 12.0 : 9.0);
    }
    ends(y);
    };
    heights();
    // (no tunnel through a hillock: it goes over that, in a cutting - so much higher there, and up to it no steeper than 8 in 100)
    bool hillock = false;
    for (size_t i = 0; i < m;) {
        if (land[i] - y[i] <= kCover - 1.5) { ++i; continue; }
        size_t j = i; double over = 0.0; for (size_t k = i; k < m && k <= j + size_t(24.0 / kStep); ++k) if (land[k] - y[k] > kCover - 1.5) { j = k; over = std::max(over, land[k] - y[k]); }
        if (s[j] - s[i] < kHillock && over < kHillockHigh) for (size_t c = i; c <= j; ++c) { hillock = true; const double up = land[c] - kDeepest; for (size_t k = c >= 120 ? c - 120 : 0; k <= std::min(c + 120, m - 1); ++k) least[k] = std::max(least[k], up - 0.085 * std::abs(s[k] - s[c])); }
        i = j + 1;
    }
    if (hillock) heights();
    }

    out = Way{}; out.tried = tried;
    // where so much land lies over it, on both sides of it too, that it goes under
    std::vector<uint8_t> under(m, 0);
    for (size_t i = 0; i < m; ++i) if (land[i] - y[i] > kCover && R[i] > 45.0) {
        const glm::dvec2 d = glm::normalize(p[std::min(i + 1, m - 1)] - p[i ? i - 1 : 0]), side(-d.y, d.x); double least = 1e9;
        for (const double o : { -9.0, -5.0, 5.0, 9.0 }) least = std::min(least, q.height(p[i].x + side.x * o, p[i].y + side.y * o));
        under[i] = least - y[i] > kCover - 1.5 ? 1 : 0;
    }
    for (size_t i = 0; i < m;) {
        if (!under[i]) { ++i; continue; }
        size_t j = i; for (size_t k = i; k < m && k <= j + size_t(24.0 / kStep); ++k) if (under[k]) j = k;      // (a dip of the land over it is no reason to come out)
        if (s[j] - s[i] >= kShortest) out.tunnels.push_back({ s[i], s[j] });
        i = j + 1;
    }
    // where it goes over water: from a little before the bank to a little past the other
    std::vector<glm::dvec2> over;
    for (size_t i = 0; i < m; ++i) if (water[i] > -1e8) { if (!over.empty() && s[i] - over.back().y < 24.0) over.back().y = s[i] + kOnLand; else over.push_back({ s[i] - kOnLand, s[i] + kOnLand }); }
    for (const glm::dvec2& t : over) if (t.x > 20.0 && t.y < s.back() - 20.0) { out.bridges.push_back(t); double w = -1e9; for (size_t i = 0; i < m; ++i) if (s[i] > t.x && s[i] < t.y) w = std::max(w, water[i]); out.waters.push_back(w); }
    const auto spanned = [&](double u) { return std::any_of(out.bridges.begin(), out.bridges.end(), [&](const glm::dvec2& t) { return u > t.x && u < t.y; }); };
    const auto bored = [&](double u) { return std::any_of(out.tunnels.begin(), out.tunnels.end(), [&](const glm::dvec2& t) { return u > t.x - 0.01 && u < t.y + 0.01; }); };
    out.metres = s.back(); out.highest = *std::max_element(y.begin(), y.end());
    for (size_t i = 0; i < m; ++i) {
        out.off.push_back(bored(s[i]) || spanned(s[i]) ? 0.0 : land[i] - y[i]);
        if (!bored(s[i])) out.cut = std::max(out.cut, land[i] - y[i]);
        if (!spanned(s[i])) out.fill = std::max(out.fill, y[i] - land[i]); out.tightest = std::min(out.tightest, R[i]);
        for (const glm::dvec2& t : out.tunnels) if (s[i] > t.x - 40.0 && s[i] < t.y + 40.0) out.mouths = std::min(out.mouths, R[i]);
        if (i) { out.up += std::max(0.0, y[i] - y[i - 1]); out.steepest = std::max(out.steepest, std::abs(y[i] - y[i - 1]) / (s[i] - s[i - 1])); }
        if (i >= 4 && i + 4 < m) { const double c = std::abs(y[i + 4] - 2.0 * y[i] + y[i - 4]) / (16.0 * kStep * kStep); if (c > 1e-9) out.crest = std::min(out.crest, 1.0 / c); }
    }
    double turned = 0.0; int way_of = 0;
    for (size_t i = 3; i + 3 < m; ++i) {      // (a hairpin: more than 130 degrees in bends under 40 m, one way round)
        const glm::dvec2 a = p[i] - p[i - 3], b = p[i + 3] - p[i]; const double x = a.x * b.y - a.y * b.x; const int sign = x < 0.0 ? -1 : 1;
        if (R[i] < 40.0 && (sign == way_of || turned == 0.0)) { const double was = turned; way_of = sign; turned += (s[i] - s[i - 1]) / R[i]; if (was < 2.27 && turned >= 2.27) ++out.hairpins; } else turned = 0.0;
    }
    // a point more between every two where it turns: a curve through them, not corners
    std::vector<double> off = std::move(out.off), metre(m, 0.0); out.off.clear(); double u = 0.0;
    const auto put = [&](glm::dvec2 a, double h, double o) { if (!out.p.empty()) u += glm::distance(a, out.p.back()); out.p.push_back(a); out.y.push_back(h); out.off.push_back(o); };
    for (size_t i = 0; i < m; ++i) {
        put(p[i], y[i], off[i]); metre[i] = u;
        if (i && i + 2 < m && std::min(R[i], R[i + 1]) < 150.0) put((9.0 * (p[i] + p[i + 1]) - p[i - 1] - p[i + 2]) / 16.0, (9.0 * (y[i] + y[i + 1]) - y[i - 1] - y[i + 2]) / 16.0, 0.5 * (off[i] + off[i + 1]));
    }
    for (std::vector<glm::dvec2>* w : { &out.tunnels, &out.bridges }) for (glm::dvec2& t : *w) for (double* v : { &t.x, &t.y }) *v = metre[size_t(std::min(ptrdiff_t(m) - 1, std::lower_bound(s.begin(), s.end(), *v - 1e-6) - s.begin()))];
    out.metres = u;
    return true;
}

bool straight(const Ask& q, Way& out, std::string* error) {
    const auto no = [&](const char* s) { if (error) *error = s; return false; };
    const double L = glm::distance(q.a, q.b); const int m = std::max(8, int(std::lround(L / kStep))) + 1; const double step = L / (m - 1);
    const glm::dvec2 d = (q.b - q.a) / L, side(-d.y, d.x);
    out = Way{}; std::vector<double> land(size_t(m), 0.0);
    for (int i = 0; i < m; ++i) {
        const glm::dvec2 p = q.a + d * (step * i); out.p.push_back(p);
        if (i > 12 && i + 12 < m && q.shut && q.shut(p.x, p.y)) return no("somebody else's place lies on the straight line");
        if (q.river && q.river(p.x, p.y) > -1e8) return no("a river lies across the straight line");
        for (const double o : { -q.half, 0.0, q.half }) land[size_t(i)] += q.height(p.x + side.x * o, p.y + side.y * o) / 3.0;
        if (land[size_t(i)] < q.water) return no("the straight line goes through water");
    }
    std::vector<double> y = land;
    // (its ends stand at their heights and level: what lies beyond them goes on so)
    const auto even = [&](double sigma) {
        const int r = int(std::ceil(2.5 * sigma / step)); std::vector<double> o(y.size());
        for (int i = 0; i < m; ++i) { double a = 0.0, b = 0.0; for (int j = -r; j <= r; ++j) { const double k = std::exp(-0.5 * (j * step / sigma) * (j * step / sigma)); a += k * (i + j < 0 ? q.ya : i + j >= m ? q.yb : y[size_t(i + j)]); b += k; } o[size_t(i)] = a / b; }
        y = std::move(o);
    };
    even(16.0);
    for (int pass = 0; pass < 24; ++pass) {
        double worst = 0.0; for (int i = 1; i < m; ++i) worst = std::max(worst, std::abs(y[size_t(i)] - y[size_t(i - 1)]) / step);
        if (worst <= kSteepStraight) break;      // (no more than it needs: every round takes some off a crest)
        y.front() = q.ya; y.back() = q.yb;
        std::vector<double> l = y, h = y; const double most = kSteepStraight * step;
        for (int i = 1; i < m; ++i) { l[size_t(i)] = std::min(l[size_t(i)], l[size_t(i - 1)] + most); h[size_t(i)] = std::max(h[size_t(i)], h[size_t(i - 1)] - most); }
        for (int i = m - 1; i-- > 0;) { l[size_t(i)] = std::min(l[size_t(i)], l[size_t(i + 1)] + most); h[size_t(i)] = std::max(h[size_t(i)], h[size_t(i + 1)] - most); }
        for (int i = 0; i < m; ++i) y[size_t(i)] = 0.5 * (l[size_t(i)] + h[size_t(i)]);
        even(9.0);
    }
    // (what the evening took off its two ends is put back over 90 m, not in one step)
    const double da = q.ya - y.front(), db = q.yb - y.back();
    for (int i = 0; i < m; ++i) { const auto k = [&](double s) { const double t = std::clamp(1.0 - s / std::min(90.0, 0.5 * L), 0.0, 1.0); return t * t * (3.0 - 2.0 * t); }; y[size_t(i)] += da * k(step * i) + db * k(step * (m - 1 - i)); }
    out.y = y; out.metres = L; out.highest = *std::max_element(y.begin(), y.end());
    for (int i = 0; i < m; ++i) {
        const size_t k = size_t(i); out.off.push_back(land[k] - y[k]); out.cut = std::max(out.cut, land[k] - y[k]); out.fill = std::max(out.fill, y[k] - land[k]);
        if (i) { out.up += std::max(0.0, y[k] - y[k - 1]); out.steepest = std::max(out.steepest, std::abs(y[k] - y[k - 1]) / step); }
        if (i >= 4 && i + 4 < m) { const double c = std::abs(y[k + 4] - 2.0 * y[k] + y[k - 4]) / (16.0 * step * step); if (c > 1e-9) out.crest = std::min(out.crest, 1.0 / c); }
    }
    return true;
}

void ease(Way& w, double at) {
    const size_t n = w.p.size(); if (w.y.size() != n || n < 3) return;
    std::vector<double> s(n, 0.0); for (size_t i = 1; i < n; ++i) s[i] = s[i - 1] + glm::distance(w.p[i], w.p[i - 1]);
    for (const auto* T : { &w.tunnels, &w.bridges }) for (const glm::dvec2& t : *T) if (at > t.x - 1.5 * kEase && at < t.y + 1.5 * kEase) return;      // (they stand at their heights)
    const double sigma = 14.0;
    for (int pass = 0; pass < 2; ++pass) {
        std::vector<double> o = w.y;
        for (size_t i = 0; i < n; ++i) if (std::abs(s[i] - at) < kEase) {
            double a = 0.0, b = 0.0;      // (its slope is kept: a line through what lies round it, not their mean)
            double sx = 0.0, sxx = 0.0, sxy = 0.0;
            for (size_t j = i; j-- > 0 && s[i] - s[j] < 3.0 * sigma;) { const double x = s[j] - s[i], k = std::exp(-0.5 * x * x / (sigma * sigma)); a += k * w.y[j]; b += k; sx += k * x; sxx += k * x * x; sxy += k * x * w.y[j]; }
            for (size_t j = i; j < n && s[j] - s[i] < 3.0 * sigma; ++j) { const double x = s[j] - s[i], k = std::exp(-0.5 * x * x / (sigma * sigma)); a += k * w.y[j]; b += k; sx += k * x; sxx += k * x * x; sxy += k * x * w.y[j]; }
            const double det = b * sxx - sx * sx; if (det < 1e-9) continue;
            const double t = 1.0 - std::abs(s[i] - at) / kEase; o[i] = glm::mix(w.y[i], (a * sxx - sx * sxy) / det, t * t * (3.0 - 2.0 * t));
        }
        if (w.off.size() == n) for (size_t i = 0; i < n; ++i) w.off[i] += w.y[i] - o[i];
        w.y = std::move(o);
    }
}

void append(Way& a, const Way& b) {
    if (a.p.empty()) { a = b; return; }
    if (b.p.empty()) return;
    double at = 0.0; for (size_t i = 1; i < a.p.size(); ++i) at += glm::distance(a.p[i], a.p[i - 1]);
    const size_t from = glm::distance(a.p.back(), b.p.front()) < 0.05 ? 1 : 0;
    a.p.insert(a.p.end(), b.p.begin() + long(from), b.p.end());
    a.y.insert(a.y.end(), b.y.begin() + long(from), b.y.end());
    if (b.off.size() == b.p.size()) a.off.insert(a.off.end(), b.off.begin() + long(from), b.off.end());
    for (const glm::dvec2& t : b.tunnels) a.tunnels.push_back(t + glm::dvec2(at));
    for (const glm::dvec2& t : b.bridges) a.bridges.push_back(t + glm::dvec2(at));
    a.waters.insert(a.waters.end(), b.waters.begin(), b.waters.end());
    a.metres += b.metres; a.up += b.up; a.hairpins += b.hairpins;
    a.highest = std::max(a.highest, b.highest); a.steepest = std::max(a.steepest, b.steepest); a.cut = std::max(a.cut, b.cut); a.fill = std::max(a.fill, b.fill);
    a.tightest = std::min(a.tightest, b.tightest); a.crest = std::min(a.crest, b.crest); a.mouths = std::min(a.mouths, b.mouths);
    a.tried.insert(a.tried.end(), b.tried.begin(), b.tried.end());
}

}  // namespace vibe::mountain_way
