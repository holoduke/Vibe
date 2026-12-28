// A hosted place's roads made into files: sector_roads_make.h.
#include "engine/sector_roads_make.h"

#include "engine/globe.h"
#include "engine/place_package.h"
#include "engine/region_make.h"
#include "engine/region_tile.h"
#include "engine/resource.h"
#include "engine/sector_check.h"
#include "engine/sector_roads.h"
#include "engine/terrain.h"
#include "engine/world_places.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <sstream>

namespace vibe::sector_roads {
namespace fs = std::filesystem;
namespace {
constexpr const char* kFrom = "# --- the roads (made by `vibe_sectors roads`: change the roads file and make them again)";
constexpr const char* kTo = "# --- to here";

std::vector<std::string> lines_of(const std::string& t) {
    std::vector<std::string> v; std::istringstream in(t); std::string l;
    while (std::getline(in, l)) { if (!l.empty() && l.back() == '\r') l.pop_back(); v.push_back(l); }
    return v;
}
bool write(const std::string& file, const std::string& t) { std::ofstream f(fs::u8path(file), std::ios::binary | std::ios::trunc); f << t; return f.good(); }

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
    double height(double x, double z) const {      // (over the place's middle)
        const glm::dvec3 q = point(x, z);
        const glm::dvec2 h = globe::home_az(q);
        return double(R.ground(world_ground_at(q, wl, 9), float(h.x), float(h.y))) + own.at(q) - at.y;
    }
};
bool read_tile(const std::string& file, region::Tile& t) { const res::Blob b = res::read("file:" + file); return b.ok && region::decode(b.bytes.data(), b.bytes.size(), t); }
}  // namespace

bool land_text(const std::string& folder, float wl, double across, double step, std::string& out, std::string* error) {
    std::string err;
    const auto no = [&](const std::string& s) { if (error) *error = s; return false; };
    const res::Blob m = res::read("file:" + folder + "/place.pkg");
    place_package::Package p;
    if (!m.ok || !place_package::parse(m.text(), p, &err)) return no(folder + "/place.pkg: " + (m.ok ? err : m.error));
    const res::Blob g = res::read("file:" + folder + "/" + p.places);
    Land W;
    if (!g.ok || !W.R.parse(places_without(std::string(g.text())), &err) || W.R.all().empty() || !W.R.all()[0].has_at) return no(folder + "/" + p.places + ": where does it stand? " + err);
    W.stand(glm::dvec3(W.R.all()[0].at), wl);
    std::error_code ec;
    const bool roads = std::string(m.text()).find(kFrom) != std::string::npos;
    for (const auto& h : p.heights) if (h.fine) {
        const std::string name = fs::u8path(h.file).filename().string(), was = folder + "/roads_base/" + name;
        region::Tile t;
        if (roads && !fs::is_regular_file(fs::u8path(was), ec)) continue;      // (made for the roads alone)
        if (!read_tile(roads ? was : folder + "/" + h.file, t)) return no(h.file + ": a damaged height tile");
        W.own.t.push_back(std::move(t));
    }
    char b[32];
    const int n = std::clamp(int(across / step), 2, 80);
    out = "      z \\ x";
    for (int i = 0; i <= n; ++i) { std::snprintf(b, sizeof(b), "%6.0f", (i - 0.5 * n) * step); out += b; }
    out += "\n";
    for (int j = 0; j <= n; ++j) {
        std::snprintf(b, sizeof(b), "%11.0f", (j - 0.5 * n) * step); out += b;
        for (int i = 0; i <= n; ++i) {
            const double h = W.height((i - 0.5 * n) * step, (j - 0.5 * n) * step);
            if (h + W.at.y < double(wl)) out += "     ~"; else { std::snprintf(b, sizeof(b), "%6.1f", h); out += b; }
        }
        out += "\n";
    }
    return true;
}

std::string manifest_without(const std::string& pkg) {
    std::string o; bool in = false;
    for (std::string l : lines_of(pkg)) {
        if (l == kFrom) { in = true; continue; }
        if (in) { if (l == kTo) in = false; continue; }
        for (const char* w : { " roads:s", " roads:l2" }) if (const size_t k = l.find(w); k != std::string::npos && l.rfind("level ", 0) == 0) l.erase(k, std::string(w).size());
        o += l + "\n";
    }
    return o;
}
std::string places_without(const std::string& places) {
    std::string o; bool in = false;
    for (const std::string& l : lines_of(places)) { if (l == kFrom) { in = true; continue; } if (in) { if (l == kTo) in = false; continue; } o += l + "\n"; }
    return o;
}

bool make(const std::string& folder, float wl, Made& out, std::string* error) {
    out = Made{};
    const auto no = [&](const std::string& s) { if (error) *error = s; return false; };
    std::string err;
    const res::Blob m = res::read("file:" + folder + "/place.pkg");
    if (!m.ok) return no("no place.pkg in " + folder);
    const std::string pkg = manifest_without(std::string(m.text()));
    place_package::Package p;
    if (!place_package::parse(pkg, p, &err)) return no("place.pkg, " + err);
    if (!p.files.empty()) return no("place.pkg is sealed: make the roads first, then vibe_placepack");
    const std::string source = p.file_of("roads");
    if (source.empty()) return no("place.pkg names no `roads <file>`");
    if (p.levels.empty()) return no("place.pkg has no `level` lines: the roads are drawn by them");
    const res::Blob rt = res::read("file:" + folder + "/" + source);
    if (!rt.ok) return no(source + " is not there");
    std::vector<Road> roads;
    if (!parse(rt.text(), roads, &err)) return no(source + ", " + err);
    if (roads.empty()) return no(source + ": no road in it");
    const res::Blob g = res::read("file:" + folder + "/" + p.places);
    if (!g.ok) return no(p.places + " is not there");
    const std::string places_was = places_without(std::string(g.text()));
    Land W; places::Registry& R = W.R;
    if (!R.parse(places_was, &err) || R.all().empty() || !R.all()[0].has_at) return no(p.places + ": where does it stand? " + err);
    W.stand(glm::dvec3(R.all()[0].at), wl);
    const glm::dvec3& at = W.at, & G = W.G; const glm::dmat3& F = W.F;
    const auto point = [&](double x, double z) { return W.point(x, z); };

    // ---- the ground it had before it had roads
    std::error_code ec;
    const std::string base = folder + "/roads_base";
    const bool had = fs::is_directory(fs::u8path(base), ec) && std::string(m.text()).find(kFrom) != std::string::npos;
    if (!had) {      // (the first time, or its ground was made anew since: what is there now is its own)
        for (const auto& f : fs::directory_iterator(fs::u8path(base), ec)) { sector::Id id; std::error_code e2; if (region::tile_of_file(f.path().filename().string(), id)) fs::remove(f.path(), e2); }
        fs::create_directories(fs::u8path(base), ec);
        for (const auto& h : p.heights) if (h.fine) { std::error_code e2; fs::copy_file(fs::u8path(folder + "/" + h.file), fs::u8path(base) / fs::u8path(h.file).filename(), fs::copy_options::overwrite_existing, e2); if (e2) return no(h.file + ": " + e2.message()); }
        std::ofstream(fs::u8path(base + "/readme.txt")) << "The place's ground without its roads (`vibe_sectors roads` makes them on this). Not part of what is hosted.\n";
    }
    Tiles& own = W.own; double far_tile = 0.0;
    for (const auto& f : fs::directory_iterator(fs::u8path(base), ec)) {
        sector::Id id;
        if (!region::tile_of_file(f.path().filename().string(), id) || id.level() != region::kTileLevel) continue;
        region::Tile t;
        if (!read_tile(base + "/" + f.path().filename().string(), t)) return no(f.path().filename().string() + ": a damaged height tile");
        // (how far its ground reaches: what is made below holds it too)
        for (int j = 0; j < region::kTileN; j += 8) for (int i = 0; i < region::kTileN; i += 8) if (t.at(i, j) != 0) {
            const glm::dvec3 d = (sector::point(id, double(i) / (region::kTileN - 1), double(j) / (region::kTileN - 1)) - G) * globe::kR;
            far_tile = std::max({ far_tile, std::abs(glm::dot(d, F[0])), std::abs(glm::dot(d, F[2])) });
        }
        own.t.push_back(std::move(t));
    }
    const auto land = [&](double x, double z) { return W.height(x, z); };

    // ---- the roads on it
    std::vector<Line> v;
    if (!build(roads, [&](glm::vec2 q) { return float(land(q.x, q.y)); }, v, out.said, &err)) return no(source + ", " + err);
    Field field; double reach = 0.0;
    for (const Line& l : v) {
        field.add(l, kGroundReach); out.metres += l.length();
        for (size_t i = 0; i < l.p.size(); ++i) reach = std::max({ reach, std::abs(double(l.p[i].x)) + l.w[i], std::abs(double(l.p[i].z)) + l.w[i] });
        for (size_t i = 0; i < l.p.size(); i += 4) if (land(l.p[i].x, l.p[i].z) + at.y < double(wl) + 0.6) {
            out.said.push_back("road " + l.name + ": the land at " + std::to_string(int(l.p[i].x)) + " " + std::to_string(int(l.p[i].z)) + " is under water or nearly - a road needs dry ground"); break; }
    }
    out.roads = int(v.size());
    const double half = std::max(reach + kGroundReach + 4.0, far_tile + 4.0);
    if (reach * 1.4143 > double(sector_check::kGroundMost)) return no("the roads go " + std::to_string(int(reach)) + " m out: a place's own ground ends " + std::to_string(int(sector_check::kGroundMost / 1.4143f)) + " m from its middle, east, west, north and south");
    const std::vector<std::string> tiles = region::make_ground(folder, { at.x, at.z }, { 0.0, 0.0 }, half, [&](double x, double z) {
        const double was = own.at(point(x, z));
        float d, y;
        if (!field.near_edge(float(x), float(z), d, y)) return float(was);
        return float(was) + ground_delta(field, float(x), float(z), float(land(x, z)));
    }, &err);
    if (tiles.empty()) return no(err);
    out.tiles = int(tiles.size());

    // ---- its files
    const std::string mesh = mesh_text(v), col = col_text(v), ways = ways_text(v, source_of(rt.text()));
    if (!write(folder + "/roads.mesh", mesh) || !write(folder + "/roads.col", col) || !write(folder + "/roads.ways", ways)) return no("could not write into " + folder);
    out.bytes = mesh.size() + col.size() + ways.size();
    for (const std::string& f : tiles) out.bytes += size_t(fs::file_size(fs::u8path(folder + "/" + f), ec));
    std::string pl = places_was;
    pl += std::string(kFrom) + "\n";
    char b[96];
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
    pl += std::string(kTo) + "\n";
    if (!R.parse(pl, &err)) return no("its own .places line is not understood: " + err);
    // the manifest: the tiles after `places`, the rest at the end, the roads into every `level`
    std::vector<std::string> L = lines_of(pkg); size_t last = 0;
    for (size_t i = 0; i < L.size(); ++i) if (L[i].rfind("level ", 0) == 0) last = i;
    const std::string block = std::string(kFrom) + "\nstream roads roads.mesh read 5400 free 6200\ncol roads.col\nways roads.ways\n"
         "material r_asphalt 38 0.85 0.85 0.87 tile 3.0\nmaterial r_dirt    9  0.98 0.88 0.74 tile 2.2\nmaterial r_verge   9  0.74 0.71 0.66 tile 1.6\nmaterial r_paint   -1 0.66 0.66 0.62\n" + kTo + "\n";
    std::string o; bool put = false;
    for (size_t i = 0; i < L.size(); ++i) {
        if (L[i].rfind("heights ", 0) == 0) continue;
        std::string l = L[i];
        if (l.rfind("level ", 0) == 0) {
            if (!put) { o += block; put = true; }      // (a stream stands before the levels that draw it)
            const std::string add = i == last ? " roads:l2" : " roads:s";
            size_t k = l.find(" draw "); if (k == std::string::npos) return no("place.pkg: a `level` without `draw`");
            k = l.find(' ', k + 6); if (k == std::string::npos) l += add; else l.insert(k, add);
        }
        o += l + "\n";
        if (l.rfind("places ", 0) == 0) for (const std::string& f : tiles) o += "heights " + f + "\n";
    }
    place_package::Package q;
    if (!place_package::parse(o, q, &err)) return no("place.pkg with its roads, " + err);
    if (!write(folder + "/" + p.places, pl) || !write(folder + "/place.pkg", o)) return no("could not write into " + folder);
    return true;
}

}  // namespace vibe::sector_roads
