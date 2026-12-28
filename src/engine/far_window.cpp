// The places seen from far away, as the graphics card reads them: far_window.h.
#include "engine/far_window.h"

#include "engine/globe.h"

#include <algorithm>
#include <cmath>
#include <cstring>

namespace vibe::far_window {
namespace {
// (shaders/far_sectors.glsl FsHead, FsCard)
struct Head { float g[4], east[4], south[4]; uint32_t off[4]; };
struct Rec  { float place[4], axes[4], grid[4]; uint32_t at[4]; };
static_assert(sizeof(Head) == 64 && sizeof(Rec) == 64);
constexpr size_t kCell = 8;

uint32_t word565(const uint8_t* c) {
    return uint32_t(c[0] * 31 + 127) / 255u | (uint32_t(c[1] * 63 + 127) / 255u) << 5 | (uint32_t(c[2] * 31 + 127) / 255u) << 11;
}
}  // namespace

std::shared_ptr<const Sizes> sizes_of(sector_card::Card c, int finest) {
    auto s = std::make_shared<Sizes>();
    if (c.cells.empty()) return s;
    s->half = c.half();
    for (const sector_card::Cell& q : c.cells) s->light += float(q.light) * float(q.light) / 65025.0f * c.cell * c.cell;
    for (int k = 0; ; ++k) {
        const bool last = c.nx <= 1 && c.nz <= 1;
        sector_card::Card next = last ? sector_card::Card{} : sector_card::coarser(c);
        if (k >= finest || last) s->of.push_back(std::move(c));
        if (last || k > 12) break;
        c = std::move(next);
    }
    return s;
}

void pack(const glm::dvec3& G, double radius, float glow, const std::vector<Item>& items, size_t room, Block& out) {
    out = {};
    const glm::dvec2 h = globe::home_az(G);
    const glm::dmat3 F = globe::frame_at(globe::Chart{}, h.x, h.y);
    const glm::dvec3 E = F[0], S = F[2];
    const float cell = float(2.0 * radius / double(kSide));
    std::vector<Rec> recs;
    std::vector<uint32_t> cells;                 // two words a cell
    std::vector<std::pair<uint32_t, uint32_t>> in;      // (grid cell, place)
    const size_t fixed = sizeof(Head) + size_t(kSide * kSide) * 4;
    for (const Item& it : items) {
        if (!it.sizes || it.sizes->of.empty()) continue;
        const sector_card::Card& c = it.sizes->of[0];
        if (glm::dot(c.G, G) < 0.9) continue;      // (a window is a flat look at the planet: not over its edge)
        size_t n = 0; for (const auto& k : it.sizes->of) n += k.cells.size();
        if (recs.size() >= kItemsMost || fixed + (recs.size() + 1) * (sizeof(Rec) + 8 * 4) + cells.size() * 4 + n * kCell > room) { ++out.left_out; continue; }
        const glm::dvec2 hc = globe::home_az(c.G);
        const glm::dmat3 Fc = globe::frame_at(globe::Chart{}, hc.x, hc.y);
        const auto flat = [&](const glm::dvec3& v) { return glm::dvec2(glm::dot(v, E), glm::dot(v, S)); };
        const glm::dvec2 p = flat(c.G - G) * globe::kR;
        if (std::abs(p.x) > radius || std::abs(p.y) > radius) continue;
        Rec r{};
        r.place[0] = float(p.x); r.place[1] = float(p.y); r.place[2] = c.y; r.place[3] = it.sizes->half;
        const glm::dvec2 ax = flat(Fc[0]), az = flat(Fc[2]);
        r.axes[0] = float(ax.x); r.axes[1] = float(ax.y); r.axes[2] = float(az.x); r.axes[3] = float(az.y);
        r.grid[0] = c.x0; r.grid[1] = c.z0; r.grid[2] = c.cell; r.grid[3] = c.step;
        r.at[0] = uint32_t(cells.size() / 2);
        r.at[1] = uint32_t(c.nx) | uint32_t(c.nz) << 8 | uint32_t(it.sizes->of.size()) << 16;
        std::memcpy(&r.at[2], &it.sizes->light, 4);
        Placed P;
        P.id = c.id; P.G = c.G; P.E = Fc[0]; P.S = Fc[2]; P.y = c.y; P.half = it.sizes->half; P.step = c.step; P.x0 = c.x0; P.z0 = c.z0;
        for (const sector_card::Card& k : it.sizes->of) {
            P.sizes.push_back({ uint32_t(cells.size() * 4), uint8_t(k.nx), uint8_t(k.nz), k.cell });
            for (const sector_card::Cell& q : k.cells) {
                P.high = std::max(P.high, float(q.high) * c.step);
                cells.push_back(uint32_t(q.top[0]) | uint32_t(q.top[1]) << 8 | uint32_t(q.top[2]) << 16 | uint32_t(q.cover) << 24);
                cells.push_back(word565(q.wall) | uint32_t(q.high) << 16 | uint32_t(q.light) << 24);
            }
        }
        // the cells of the grid it is seen in
        const float reach = std::max(it.sizes->half, it.sizes->light > 0.0f ? glow : 0.0f);
        const auto g = [&](double v) { return std::clamp(int(std::floor(v / double(cell))) + kSide / 2, 0, kSide - 1); };
        for (int j = g(p.y - reach); j <= g(p.y + reach); ++j)
            for (int i = g(p.x - reach); i <= g(p.x + reach); ++i) in.push_back({ uint32_t(j * kSide + i), uint32_t(recs.size()) });
        recs.push_back(r);
        out.places.push_back(std::move(P));
    }
    if (recs.empty()) return;
    std::sort(in.begin(), in.end());             // (within a cell the nearer place first: it came first)
    std::vector<uint32_t> grid(size_t(kSide) * size_t(kSide), 0u), list;
    for (size_t a = 0; a < in.size();) {
        size_t b = a;
        while (b < in.size() && in[b].first == in[a].first) ++b;
        const size_t n = std::min(b - a, size_t(kInCell));
        grid[in[a].first] = uint32_t(list.size()) << 4 | uint32_t(n);
        for (size_t k = 0; k < n; ++k) list.push_back(in[a + k].second);
        a = b;
    }
    Head H{};
    for (int k = 0; k < 3; ++k) { H.g[k] = float(G[k]); H.east[k] = float(E[k]); H.south[k] = float(S[k]); }
    H.g[3] = cell; H.east[3] = float(kSide); H.south[3] = float(recs.size());
    const auto up = [](size_t v) { return (v + 15) & ~size_t(15); };
    size_t at = sizeof(Head);
    H.off[0] = uint32_t(at); at += grid.size() * 4;
    H.off[2] = uint32_t(at = up(at)); at += recs.size() * sizeof(Rec);
    H.off[3] = uint32_t(at = up(at)); at += cells.size() * 4;
    H.off[1] = uint32_t(at = up(at)); at += list.size() * 4;
    if (at > room) {                             // (hardly: many places over each other)
        list.resize((room - H.off[1]) / 4); at = H.off[1] + list.size() * 4;
        for (uint32_t& w : grid) if ((w >> 4) + (w & 15u) > list.size()) w = 0;
    }
    out.bytes.resize(up(at));
    std::memcpy(out.bytes.data(), &H, sizeof(H));
    std::memcpy(out.bytes.data() + H.off[0], grid.data(), grid.size() * 4);
    std::memcpy(out.bytes.data() + H.off[2], recs.data(), recs.size() * sizeof(Rec));
    std::memcpy(out.bytes.data() + H.off[3], cells.data(), cells.size() * 4);
    if (!list.empty()) std::memcpy(out.bytes.data() + H.off[1], list.data(), list.size() * 4);
    for (Placed& P : out.places) for (Placed::Size& s : P.sizes) s.first += H.off[3];
}

}  // namespace vibe::far_window
