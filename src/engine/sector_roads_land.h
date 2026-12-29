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
    "stream roads roads.ways read 5400 free 6200\ncol roads.col\nways roads.ways\n"
    "material r_asphalt 38 0.85 0.85 0.87 tile 3.0\nmaterial r_dirt    9  0.98 0.88 0.74 tile 2.2\nmaterial r_verge   9  0.74 0.71 0.66 tile 1.6\nmaterial r_paint   -1 0.66 0.66 0.62\n"
    "material r_rail    -5 0.40 0.415 0.425\nmaterial r_post    -6 0.84 0.84 0.81\nmaterial r_black   -1 0.035 0.035 0.038\nmaterial r_red     -6 0.60 0.045 0.035\nmaterial r_glint   -6 0.95 0.80 0.45\n";
// ... and of its tunnels, where it has any (sector_tunnel.h)
inline constexpr const char* kTunnelLines =
    "roomlights 1300 1500\n"
    // the portal: granite in three tones, dressed stone, mortar (tunnel_stone.glsl), bronze
    "material t_stone    -91 0.430 0.422 0.408 clean\nmaterial t_stone2   -91 0.355 0.350 0.342 clean\nmaterial t_stone3   -91 0.500 0.488 0.468 clean\nmaterial t_dressed  -91 0.500 0.490 0.472 clean\n"
    "material t_mortar   -91 0.330 0.318 0.296 clean\nmaterial t_pipe     -14 0.085 0.050 0.032 clean\nmaterial t_gravel   7 0.42 0.41 0.39 tile 1.6 clean\nmaterial t_bronze   -14 0.055 0.045 0.035 clean\n"
    // the tube
    "material t_vault    -89 0.56 0.55 0.525 own 0.034 0.033 0.031 clean\nmaterial t_base     24 1.25 1.26 1.28 tile 2.4 own 0.012 0.012 0.011 clean\nmaterial t_kerb     -90 0.42 0.415 0.40 own 0.012 0.012 0.011 clean\n"
    "material t_walk     -90 0.34 0.337 0.325 own 0.012 0.012 0.011 clean\nmaterial t_panel    -88 0.78 0.78 0.74 own 0.045 0.044 0.041 clean\nmaterial t_panel_low -88 0.74 0.735 0.69 own 0.040 0.039 0.036 clean\n"
    "material t_green    -14 0.02 0.27 0.12 own 0.004 0.030 0.014 clean\nmaterial t_niche    -14 0.82 0.82 0.80 own 0.10 0.10 0.095 clean\nmaterial t_joint    -1 0.06 0.06 0.06 clean\nmaterial t_dark     -1 0.025 0.025 0.027 clean\n"
    "material t_steel    -72 0.50 0.51 0.52 clean\nmaterial t_alu      -3 0.68 0.69 0.70 clean\nmaterial t_cable    -14 0.025 0.025 0.028 clean\nmaterial t_lampbody -14 0.30 0.31 0.32\nmaterial t_fan      -14 0.52 0.54 0.55 clean\n"
    "material t_door     -14 0.02 0.20 0.09 clean\nmaterial t_orange   -14 0.72 0.17 0.015 clean\nmaterial t_red      -14 0.52 0.015 0.010 clean\nmaterial t_white    -14 0.86 0.86 0.84 own 0.16 0.16 0.155 clean\nmaterial t_blue     -14 0.015 0.075 0.34 clean\n"
    "material t_red_off  -14 0.16 0.012 0.010 clean\nmaterial t_amber_off -14 0.22 0.11 0.010 clean\n"
    // what gives light
    "material t_lamp     -1 1.0 0.97 0.90 glow 5.6 5.3 4.7 day\nmaterial t_lamp_hi  -1 1.0 0.98 0.93 glow 8.0 7.7 7.0 day\nmaterial t_led      -1 1.0 1.0 1.0 glow 3.4 3.4 3.3 day\n"
    "material t_exit     -1 0.02 0.42 0.17 glow 0.02 0.75 0.30 day\nmaterial t_blue_lit -1 0.02 0.10 0.50 glow 0.03 0.22 1.15 day\nmaterial t_go       -1 0.1 1.0 0.35 glow 0.25 4.2 1.3 day\nmaterial t_stop     -1 1.0 0.1 0.05 glow 4.4 0.22 0.10 day\n"
    // the road's sheet in it, dry and pale; what is lit; the small things, seen from near only (sector_tunnel_fine.cpp)
    "material r_tunnel   38 2.30 2.28 2.24 tile 3.0 clean\nmaterial t_edge     -14 0.55 0.55 0.53 clean\nmaterial t_yellow   -14 0.85 0.55 0.02 clean\nmaterial t_red_lit  -1 0.55 0.02 0.01 glow 1.5 0.05 0.03 day\nmaterial t_white_lit -1 0.9 0.9 0.88 glow 1.35 1.35 1.28 day\n"
    "material f_steel    -72 0.50 0.51 0.52 near 60 clean\nmaterial f_dark     -1 0.022 0.022 0.024 near 60 clean\nmaterial f_iron     -14 0.105 0.103 0.100 near 60 clean\nmaterial f_paint    -1 0.055 0.055 0.06 near 60 clean\n"
    "material t_far      -1 0.34 0.335 0.32 own 0.075 0.073 0.067 clean\nmaterial t_farwall  -1 0.70 0.69 0.65 own 0.17 0.165 0.15 clean\n";


// ... and of its bridges (sector_bridge.h): the portals' granite, a walkway of the same
inline constexpr const char* kBridgeLines =
    "material b_stone    -91 0.430 0.422 0.408 clean\nmaterial b_stone2   -91 0.355 0.350 0.342 clean\nmaterial b_stone3   -91 0.500 0.488 0.468 clean\nmaterial b_dressed  -91 0.500 0.490 0.472 clean\n"
    "material b_mortar   -91 0.330 0.318 0.296 clean\nmaterial b_walk     -91 0.420 0.412 0.398 clean\n";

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
    // what the place's own `ground` lines raise or lower the land by
    double levelled(double x, double z) const {
        const glm::dvec3 q = point(x, z); const glm::dvec2 h = globe::home_az(q); const float f = world_ground_at(q, wl, 9);
        return double(R.ground(f, float(h.x), float(h.y))) - double(f);
    }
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
