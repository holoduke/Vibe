#pragma once
// The land under a place's roads, and the files made of them: shared by the two makers, sector_roads_make.cpp (a place's own roads) and
// sector_link.cpp (the road from one place to another). Tools only, nothing of it is in the game.
#include "engine/globe.h"
#include "engine/region_tile.h"
#include "engine/resource.h"
#include "engine/sector.h"
#include "engine/sector_roads.h"
#include "engine/terrain.h"
#include "engine/world_places.h"

#include <algorithm>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <functional>
#include <sstream>
#include <string>
#include <vector>

namespace vibe::sector_roads {
inline constexpr const char* kFrom = "# --- the roads (made by `vibe_sectors roads`: change the roads file and make them again)";
inline constexpr const char* kTo = "# --- to here";
// The lines of a manifest that draw them: a stream, what nothing grows on, the middle lines, the surfaces.
inline constexpr const char* kManifestLines =
    "stream roads roads.mesh read 5400 free 6200\ncol roads.col\nways roads.ways\n"
    "material r_asphalt 38 0.85 0.85 0.87 tile 3.0\nmaterial r_dirt    9  0.98 0.88 0.74 tile 2.2\nmaterial r_verge   9  0.74 0.71 0.66 tile 1.6\nmaterial r_paint   -1 0.66 0.66 0.62\n";

inline std::vector<std::string> lines_of(const std::string& t) {
    std::vector<std::string> v; std::istringstream in(t); std::string l;
    while (std::getline(in, l)) { if (!l.empty() && l.back() == '\r') l.pop_back(); v.push_back(l); }
    return v;
}
inline bool write(const std::string& file, const std::string& t) { std::ofstream f(std::filesystem::u8path(file), std::ios::binary | std::ios::trunc); f << t; return f.good(); }

// The place's own height tiles, read once.
struct Tiles {
    std::vector<region::Tile> t;
    double at(const glm::dvec3& G) const {
        for (const region::Tile& q : t) if (glm::dvec2 f; sector::cell_at(G, region::kTileLevel, &f) == q.id) return double(region::sample_raw(q, float(f.x), float(f.y)));
        return 0.0;
    }
};
// The land a place lies on: the formula's, as its .places file levels it, with its own tiles over it.
struct Land {
    places::Registry R; Tiles own;
    glm::dvec3 at{0.0}, G{0.0}; glm::dmat3 F{1.0}; float wl = 0.0f;
    void stand(const glm::dvec3& a, float w) { at = a; wl = w; G = globe::to_planet(globe::Chart{}, at.x, at.z); F = globe::frame_at(globe::Chart{}, at.x, at.z); }
    glm::dvec3 point(double x, double z) const { return glm::normalize(G + (F[0] * x + F[2] * z) / globe::kR); }
    glm::dvec2 local(const glm::dvec3& q) const { const glm::dvec3 d = q / glm::dot(q, G); return glm::dvec2(glm::dot(d, F[0]), glm::dot(d, F[2])) * globe::kR; }      // (point()'s way back)
    double height(double x, double z) const {      // (over the place's middle)
        const glm::dvec3 q = point(x, z);
        const glm::dvec2 h = globe::home_az(q);
        return double(R.ground(world_ground_at(q, wl, 9), float(h.x), float(h.y))) + own.at(q) - at.y;
    }
};
inline bool read_tile(const std::string& file, region::Tile& t) { const res::Blob b = res::read("file:" + file); return b.ok && region::decode(b.bytes.data(), b.bytes.size(), t); }

// The land a road's bed is dug out of, at one sample of a height tile: under the road the highest there is between this sample and the next
// (they lie 1.2 m apart, and the land has crests between them that came up through the asphalt).
inline double crest(const Field& f, const std::function<double(double, double)>& land, double x, double z) {
    double h = land(x, z);
    float d, y;
    if (!f.near_edge(float(x), float(z), d, y) || d > 1.0f) return h;
    for (int j = -2; j <= 2; ++j) for (int i = -2; i <= 2; ++i) if (i || j) h = std::max(h, land(x + 0.36 * i, z + 0.36 * j));
    return h;
}
// How near the ground as it is made comes to the roads' surface from below, looked at every 40 cm, where it has settled and in its
// dents too (road_wear.h): the game lays stones and ruts of up to kStones on the ground close by.
constexpr double kStones = 0.10;
struct Gap { double least = 1e9, share = 0.0; glm::dvec2 at{0.0}; };      // (share: of the surface, how much lies nearer than kStones)
inline Gap gap_under(const std::vector<Line>& lines, const std::function<double(double, double)>& ground) {
    Gap g; size_t n = 0, close = 0;
    for (const Line& l : lines) {
        const road_wear::Wear wear = wear_of(l); float s = l.s0;
        for (size_t i = 1; i < l.p.size(); ++i) {
            const glm::dvec3 a = l.p[i - 1], b = l.p[i];
            const double len = std::hypot(b.x - a.x, b.z - a.z);
            const float s0 = s; s += glm::distance(l.p[i], l.p[i - 1]);
            if (len < 1e-3) continue;
            const glm::dvec2 m(-(b.z - a.z) / len, (b.x - a.x) / len);
            for (double u = 0.0; u < len; u += 0.4) {
                const glm::dvec3 c = glm::mix(a, b, u / len);
                const double w = glm::mix(double(l.w[i - 1]), double(l.w[i]), u / len);
                for (double x = -w; x <= w; x += 0.4) {
                    const glm::dvec2 q(c.x + m.x * x, c.z + m.y * x);
                    const double d = c.y + double(kCrown) * (1.0 - std::abs(x) / std::max(w, 0.1)) + double(wear.height(glm::mix(s0, s, float(u / len)), float(x))) - ground(q.x, q.y);
                    ++n; if (d < kStones) ++close;
                    if (d < g.least) { g.least = d; g.at = q; }
                }
            }
        }
    }
    g.share = n ? double(close) / double(n) : 0.0;
    return g;
}
inline void say_gap(const Gap& g, std::vector<std::string>& said) {
    if (g.least >= kStones) return;
    char b[200]; std::snprintf(b, sizeof(b), "the land comes within %.0f cm of the road's surface at %.0f %.0f (%.2f %% of it lies that near): stones may show through", 100.0 * g.least, g.at.x, g.at.y, 100.0 * g.share);
    said.push_back(b);
}

// The roads as claims of a .places file (home coordinates): no tree, rock or house on them.
inline std::string claims(const std::vector<Line>& v, const std::function<glm::dvec3(double, double)>& point) {
    std::string pl; char b[96];
    for (const Line& l : v) {
        std::snprintf(b, sizeof(b), "  road %.1f", double(l.half) + (l.turn ? 0.0 : 0.3)); std::string row = b; int n = 0;
        for (size_t i = 0; i < l.p.size(); i = i + 1 == l.p.size() ? i + 1 : std::min(i + 4, l.p.size() - 1)) {
            const glm::dvec2 h = globe::home_az(point(l.p[i].x, l.p[i].z));
            std::snprintf(b, sizeof(b), " %.1f %.1f", h.x, h.y); row += b;
            if (++n == 24 && i + 1 < l.p.size()) { pl += row + "\n"; std::snprintf(b, sizeof(b), "  road %.1f %.1f %.1f", double(l.half) + (l.turn ? 0.0 : 0.3), h.x, h.y); row = b; n = 1; }
        }
        if (n > 1) pl += row + "\n";
        if (l.turn) for (const bool e : { false, true }) {      // (a turning place: a short wide piece)
            const size_t k = e ? l.p.size() - 1 : 0; const glm::vec3 a = l.p[k], c = l.p[e ? k - 6 : 6];
            const glm::vec2 d = glm::normalize(glm::vec2(c.x - a.x, c.z - a.z)), q = glm::vec2(a.x, a.z) + d * kTurnOut;
            const glm::dvec2 h = globe::home_az(point(q.x, q.y)), h2 = globe::home_az(point(q.x + d.x, q.y + d.y));
            std::snprintf(b, sizeof(b), "  road %.1f %.1f %.1f %.1f %.1f\n", double(kTurnOut) - 1.0, h.x, h.y, h2.x, h2.y); pl += b;
        }
    }
    return pl;
}
}  // namespace vibe::sector_roads
