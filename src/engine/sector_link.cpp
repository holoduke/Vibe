// A road from one sector to another: sector_link.h.
#include "engine/sector_link.h"

#include "engine/sector_bridge.h"
#include "engine/highway.h"
#include "engine/mountain_way.h"
#include "engine/water_course.h"
#include "engine/place_package.h"
#include "engine/region_make.h"
#include "engine/sector_register.h"
#include "engine/sector_roads_land.h"
#include "engine/sector_scenery.h"
#include "engine/sector_tunnel.h"
#include "engine/settlements.h"
#include "engine/bruna_vent.h"
#include "engine/volcano.h"

#include <cmath>
#include <future>
#include <limits>
#include <memory>
#include <queue>

namespace vibe::sector_link {
namespace fs = std::filesystem;
namespace sr = sector_register;
using sector_roads::Field;
using sector_roads::Land;
using sector_roads::Line;
namespace {
std::string tunnel_name(const std::string& place) {      // (as it stands over its portals: capitals)
    std::string o; for (const char c : place) o += c >= 'a' && c <= 'z' ? char(c - 32) : (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') ? c : ' ';
    if (o.size() > 20) o.resize(20);
    return o + " TUNNEL";
}
float smooth(float t) { t = std::clamp(t, 0.0f, 1.0f); return t * t * (3.0f - 2.0f * t); }
glm::vec2 flat(glm::vec3 p) { return { p.x, p.z }; }

// A line's points at even steps, its ends kept.
std::vector<glm::dvec2> even(const std::vector<glm::dvec2>& v, double step) {
    std::vector<double> s(v.size(), 0.0);
    for (size_t i = 1; i < v.size(); ++i) s[i] = s[i - 1] + glm::distance(v[i], v[i - 1]);
    const int n = std::max(1, int(std::lround(s.back() / step)));
    std::vector<glm::dvec2> o; size_t k = 0;
    for (int i = 0; i <= n; ++i) {
        const double u = s.back() * double(i) / double(n);
        while (k + 2 < v.size() && s[k + 1] < u) ++k;
        const double d = s[k + 1] - s[k];
        o.push_back(glm::mix(v[k], v[k + 1], d > 1e-9 ? std::clamp((u - s[k]) / d, 0.0, 1.0) : 0.0));
    }
    return o;
}
}  // namespace

bool find_way(const Ask& q, std::vector<glm::dvec2>& out, std::string* error) {
    const auto no = [&](const char* s) { if (error) *error = s; return false; };
    const double kLead = 90.0;                    // (straight on out of the road it leaves, this far)
    const glm::dvec2 A = q.a + q.da * kLead, B = q.b + q.db * kLead;
    const double L = glm::distance(A, B);
    if (L > kLongest) return no("the two lie more than 60 km apart");
    if (L < 40.0) { out = { q.a, q.a + q.da * std::min(kLead, 0.3 * glm::distance(q.a, q.b)), q.b + q.db * std::min(kLead, 0.3 * glm::distance(q.a, q.b)), q.b }; return true; }
    const double g = std::clamp(L / 300.0, 20.0, 60.0), wide = std::max(600.0, 0.3 * L);
    const glm::dvec2 lo = glm::min(A, B) - wide, hi = glm::max(A, B) + wide;
    const int nx = int((hi.x - lo.x) / g) + 1, nz = int((hi.y - lo.y) / g) + 1;
    const size_t n = size_t(nx) * size_t(nz);
    const auto at = [&](int i, int j) { return lo + glm::dvec2(double(i), double(j)) * g; };
    std::vector<float> h(n, std::numeric_limits<float>::quiet_NaN());
    std::vector<int8_t> bar(n, -1);
    const auto high = [&](int i, int j) { float& v = h[size_t(j) * size_t(nx) + size_t(i)]; if (std::isnan(v)) { const glm::dvec2 p = at(i, j); v = float(q.height(p.x, p.y)); } return double(v); };
    const auto barred = [&](int i, int j) {
        int8_t& b = bar[size_t(j) * size_t(nx) + size_t(i)];
        if (b < 0) { const glm::dvec2 p = at(i, j); b = high(i, j) < q.water || (q.shut && q.shut(p.x, p.y)) ? 1 : 0; }
        return b != 0;
    };
    const auto node = [&](glm::dvec2 p) { return glm::ivec2(std::clamp(int(std::lround((p.x - lo.x) / g)), 1, nx - 2), std::clamp(int(std::lround((p.y - lo.y) / g)), 1, nz - 2)); };
    const glm::ivec2 a = node(A), b = node(B);
    // how steep the land lies across a road there: what has to be cut and banked
    std::vector<float> lean(n, -1.0f);
    const auto tilt = [&](int i, int j) {
        float& t = lean[size_t(j) * size_t(nx) + size_t(i)];
        if (t < 0.0f) {
            const int i0 = std::max(i - 1, 0), i1 = std::min(i + 1, nx - 1), j0 = std::max(j - 1, 0), j1 = std::min(j + 1, nz - 1);
            const double x = (high(i1, j) - high(i0, j)) / (g * (i1 - i0)), z = (high(i, j1) - high(i, j0)) / (g * (j1 - j0));
            t = float(std::sqrt(x * x + z * z));
        }
        return double(t);
    };
    static constexpr int kStep[16][2] = { { 1, 0 }, { -1, 0 }, { 0, 1 }, { 0, -1 }, { 1, 1 }, { 1, -1 }, { -1, 1 }, { -1, -1 }, { 1, 2 }, { 2, 1 }, { -1, 2 }, { -2, 1 }, { 1, -2 }, { 2, -1 }, { -1, -2 }, { -2, -1 } };
    std::vector<float> cost(n, 1e30f);
    std::vector<int8_t> from(n, -1);
    std::vector<uint8_t> done(n, 0);
    using Q = std::pair<float, uint32_t>;
    std::priority_queue<Q, std::vector<Q>, std::greater<Q>> open;
    const auto ix = [&](int i, int j) { return uint32_t(j) * uint32_t(nx) + uint32_t(i); };
    cost[ix(a.x, a.y)] = 0.0f; open.push({ 0.0f, ix(a.x, a.y) });
    bool there = false;
    while (!open.empty()) {
        const uint32_t k = open.top().second; open.pop();
        if (done[k]) continue;
        done[k] = 1;
        const int i = int(k % uint32_t(nx)), j = int(k / uint32_t(nx));
        if (i == b.x && j == b.y) { there = true; break; }
        for (int d = 0; d < 16; ++d) {
            const int u = i + kStep[d][0], v = j + kStep[d][1];
            if (u < 0 || v < 0 || u >= nx || v >= nz || done[ix(u, v)]) continue;
            if (barred(u, v) && !(u == b.x && v == b.y)) continue;
            if (d >= 8 && (barred(i + kStep[d][0] / 2, j + kStep[d][1] / 2) || barred(i + (kStep[d][0] + (kStep[d][0] > 0 ? 1 : -1)) / 2, j + (kStep[d][1] + (kStep[d][1] > 0 ? 1 : -1)) / 2))) continue;
            const double len = g * std::sqrt(double(kStep[d][0] * kStep[d][0] + kStep[d][1] * kStep[d][1]));
            const double grade = std::abs(high(u, v) - high(i, j)) / len, side = tilt(u, v);
            double w = 1.0 + 1.6 * (grade / 0.08) * (grade / 0.08) + 1.2 * std::min((side / 0.22) * (side / 0.22), 12.0);
            if (grade > 0.11) w += 400.0 * (grade - 0.11);
            const float c = cost[k] + float(len * w);
            if (c < cost[ix(u, v)]) {
                cost[ix(u, v)] = c; from[ix(u, v)] = int8_t(d);
                open.push({ c + float(glm::distance(at(u, v), at(b.x, b.y))), ix(u, v) });
            }
        }
    }
    if (!there) return no("no way over dry land between the two");
    std::vector<glm::dvec2> way;
    for (int i = b.x, j = b.y; ;) {
        way.push_back(at(i, j));
        const int8_t d = from[ix(i, j)];
        if (d < 0) break;
        i -= kStep[d][0]; j -= kStep[d][1];
    }
    std::reverse(way.begin(), way.end());
    way.front() = A; way.back() = B;
    if (way.size() < 2) way = { A, B };
    way.insert(way.begin(), { q.a, q.a + q.da * (0.5 * kLead) }); way.insert(way.end(), { q.b + q.db * (0.5 * kLead), q.b });
    // smoothed for as much as the water and the houses leave room for
    const std::vector<glm::dvec2> raw = even(way, 24.0);
    const auto clear = [&](const std::vector<glm::dvec2>& v) {
        for (size_t i = 6; i + 6 < v.size(); ++i) if (q.height(v[i].x, v[i].y) < q.water || (q.shut && q.shut(v[i].x, v[i].y))) return false;
        return true;
    };
    std::vector<glm::dvec2> v = raw;
    for (const int passes : { 60, 30, 14, 6, 2 }) {
        v = raw;
        for (int p = 0; p < passes; ++p) {
            std::vector<glm::dvec2> t = v;
            for (size_t i = 2; i + 2 < v.size(); ++i) t[i] = 0.25 * v[i - 1] + 0.5 * v[i] + 0.25 * v[i + 1];
            v = std::move(t);
        }
        if (clear(v)) break;
    }
    // its ends: straight on out of the road it leaves, in one bend to where the way runs (smoothing alone leaves a corner there)
    size_t ends = 0;
    const auto lead = [&](std::vector<glm::dvec2>& w, glm::dvec2 d) {
        const size_t k = std::min<size_t>(9, w.size() / 3);
        if (k < 2) return;
        const glm::dvec2 p0 = w[0], p1 = w[k], m1 = glm::normalize(w[k + 1] - w[k - 1]);
        const double D = 1.1 * glm::distance(p0, p1);
        std::vector<glm::dvec2> t{ p0 };
        for (size_t i = 1; i < 2 * k; ++i) {      // (points twice as close as the way's own)
            const double u = 0.5 * double(i) / double(k), u2 = u * u, u3 = u2 * u;
            t.push_back(p0 * (2.0 * u3 - 3.0 * u2 + 1.0) + d * (D * (u3 - 2.0 * u2 + u)) + p1 * (3.0 * u2 - 2.0 * u3) + m1 * (D * (u3 - u2)));
        }
        w.erase(w.begin(), w.begin() + ptrdiff_t(k));
        w.insert(w.begin(), t.begin(), t.end());
        ends += 2 * k;
    };
    lead(v, q.da);
    std::reverse(v.begin(), v.end());
    lead(v, q.db);
    std::reverse(v.begin(), v.end());
    out.clear();
    for (size_t i = 0; i < v.size(); ++i) if (i <= ends / 2 || i + 1 + ends / 2 >= v.size() || (i - ends / 2) % 2 == 0) out.push_back(v[i]);      // (between the bends every second one)
    return true;
}

namespace {
constexpr float kRound = 9216.0f;      // m (a multiple of the 9 m of the line along its middle and of the asphalt's tile)
// One of the two places: its ground, its roads as they lie.
struct Side {
    std::string name, folder; Land W; std::vector<Line> roads;
    int road = -1; bool last = false;
    glm::dvec3 end() const { const glm::vec3 p = last ? roads[size_t(road)].p.back() : roads[size_t(road)].p.front(); return { double(p.x), double(p.y), double(p.z) }; }
    bool level = false;             // a road of the level itself (`home:<road>`): it lies in the ground, and its place is not the register's
    double grounds() const {      // (how far from its middle its houses and yards reach)
        double r = 60.0;
        if (W.R.all().empty()) return 0.0;
        const places::Place& p = W.R.all()[0];
        const auto shape = [&](places::Shape k, const glm::vec4& a) {
            if (k == places::Shape::Rect) for (const float x : { a.x, a.z }) for (const float z : { a.y, a.w }) r = std::max(r, 25.0 + glm::distance(glm::dvec2(x, z), glm::dvec2(W.at.x, W.at.z)));
            else if (k == places::Shape::Disc) r = std::max(r, 25.0 + double(a.z) + glm::distance(glm::dvec2(a.x, a.y), glm::dvec2(W.at.x, W.at.z)));
        };
        shape(p.shape, p.a); for (const auto& q : p.more) shape(q.first, q.second);
        return std::min(r, 600.0);
    }
    // Metres from the home coordinates `h` to its outlines (what it levels, and stands on); without any: a great many
    double beside(glm::dvec2 h) const {
        double r = 1e9;
        if (W.R.all().empty()) return r;
        const places::Place& p = W.R.all()[0];
        const auto shape = [&](places::Shape k, const glm::vec4& a) {
            if (k == places::Shape::Rect) r = std::min(r, glm::length(glm::max(glm::max(glm::dvec2(a.x, a.y) - h, h - glm::dvec2(a.z, a.w)), glm::dvec2(0.0))));
            else if (k == places::Shape::Disc) r = std::min(r, std::max(0.0, glm::distance(h, glm::dvec2(a.x, a.y)) - double(a.z)));
        };
        shape(p.shape, p.a); for (const auto& q : p.more) shape(q.first, q.second);
        return r;
    }
    glm::dvec2 out_of() const {      // (the way its road runs where it ends)
        const auto& p = roads[size_t(road)].p; const size_t n = p.size(), k = std::min<size_t>(2, n - 1);
        return glm::normalize(glm::dvec2(last ? flat(p[n - 1]) - flat(p[n - 1 - k]) : flat(p[0]) - flat(p[k])));
    }
};
bool read_side(const std::string& folder, float wl, Side& S, std::string& why, bool roads = true) {
    std::string err;
    const res::Blob m = res::read("file:" + folder + "/place.pkg");
    place_package::Package p;
    if (!m.ok || !place_package::parse(m.text(), p, &err)) { why = folder + "/place.pkg: " + (m.ok ? err : m.error); return false; }
    const res::Blob g = res::read("file:" + folder + "/" + p.places);
    if (!g.ok || !S.W.R.parse(g.text(), &err) || S.W.R.all().empty() || !S.W.R.all()[0].has_at) { why = folder + "/" + p.places + ": where does it stand? " + err; return false; }
    S.W.stand(glm::dvec3(S.W.R.all()[0].at), wl);
    for (const auto& h : p.heights) if (h.fine) {
        region::Tile t;
        if (!sector_roads::read_tile(folder + "/" + h.file, t)) { why = folder + "/" + h.file + ": a damaged height tile"; return false; }
        S.W.own.t.push_back(std::move(t));
    }
    S.folder = folder;
    const std::string ways = p.file_of("ways");
    if (ways.empty() && !roads) return true;
    const res::Blob w = ways.empty() ? res::Blob{} : res::read("file:" + folder + "/" + ways);
    if (!w.ok || !sector_roads::parse_ways(w.text(), S.roads, nullptr, &err) || S.roads.empty()) { why = p.id + " has no roads yet: give it a roads file and run `vibe_sectors roads " + folder + "`" + (err.empty() ? "" : " (" + err + ")"); return false; }
    return true;
}
// ... or one end of a road of the level the game starts in (`home:<package>/<road>`, highway.h): its last 300 m.
bool read_home(const std::string& road, float wl, Side& S, std::string& why) {
    highway::build(wl);
    const std::vector<glm::vec3>* p = highway::road_points(road);
    if (!p || p->size() < 8) { why = "the level has no road " + road; return false; }
    const glm::vec3 e = p->back();
    S.level = true; S.W.stand(glm::dvec3(e), wl);
    Line l; l.name = road; l.half = highway::kPaved * highway::road_width(road); l.crown_a = l.crown_b = highway::cross_fall(highway::kPaved);
    float m = 0.0f; size_t i = p->size() - 1;
    for (; i > 0 && m < 300.0f; --i) m += glm::distance((*p)[i], (*p)[i - 1]);
    for (; i < p->size(); ++i) {
        const glm::vec3 q = (*p)[i]; const glm::dvec2 at = S.W.local(globe::to_planet(globe::Chart{}, double(q.x), double(q.z)));
        l.p.push_back({ float(at.x), q.y - e.y - l.crown_b, float(at.y) }); l.w.push_back(l.half);
    }
    S.roads = { l }; S.road = 0; S.last = true;
    return true;
}
std::vector<std::string> words(const std::string& s, char at) { std::vector<std::string> v(1); for (const char c : s) if (c == at) v.emplace_back(); else v.back() += c; return v; }
}  // namespace

// The link as its pieces in the folder have it: its middle line, its heights, its tunnels and bridges (`keep`).
static bool laid_now(const std::string& dir, float wl, const std::function<glm::dvec2(const glm::dvec3&)>& local, bool of_level, mountain_way::Way& out, std::string& err) {
    out = mountain_way::Way{}; double at = 0.0;
    for (int n = 1; fs::exists(fs::path(dir) / std::to_string(n) / "roads.ways"); ++n) {
        const std::string d = dir + "/" + std::to_string(n); std::string text; bool gone = false;
        std::vector<Line> v; if (!sr::read_address(d + "/roads.ways", text, gone, &err) || !sector_roads::parse_ways(text, v, nullptr, &err)) return false;
        if (v.size() != 1 || v[0].p.size() < 2) { err = d + "/roads.ways is no piece of a link"; return false; }
        if (!sr::read_address(d + "/road.places", text, gone, &err)) return false;
        glm::dvec3 o(0.0); { std::istringstream ls(text); std::string row; bool on = false; while (!on && std::getline(ls, row)) { std::istringstream w(row); std::string k; w >> k; if (k == "at" && w >> o.x >> o.y >> o.z) on = true; } if (!on) { err = d + "/road.places has no `at`"; return false; } }
        const Line& l = v[0]; Land W; W.stand(o, wl);
        double u = 0.0, up = 0.0; const float len = l.length();
        std::vector<glm::dvec2> metre;      // (what stands on it is named by its metres up and down the slopes; the planner's are the map's)
        const auto on_map = [&](float v) { size_t k = 1; while (k + 1 < metre.size() && metre[k].x < double(v)) ++k; const glm::dvec2 a = metre[k - 1], b = metre[k]; return glm::mix(a.y, b.y, b.x > a.x ? std::clamp((double(v) - a.x) / (b.x - a.x), 0.0, 1.0) : 0.0); };
        for (size_t i = 0; i < l.p.size(); ++i) {
            if (i) { u += double(glm::distance(flat(l.p[i]), flat(l.p[i - 1]))); up += double(glm::distance(l.p[i], l.p[i - 1])); }
            if (n == 1 && !of_level && i == 0) continue;      // (the point inside the turning place it leaves: make puts one there itself)
            const glm::dvec2 p = local(W.point(double(l.p[i].x), double(l.p[i].z)));
            if (!out.p.empty() && glm::distance(p, out.p.back()) < 0.3) { metre.push_back({ up, at }); continue; }      // (two pieces share the point they are cut at)
            if (!out.p.empty()) at += glm::distance(p, out.p.back());
            metre.push_back({ up, at });
            out.p.push_back(p); out.y.push_back(o.y + double(l.p[i].y) + double(l.crown(float(u), len)) - (n == 1 && of_level ? 0.012 * (1.0 - double(smooth(float(u / 6.0)))) : 0.0));
        }
        for (const auto& t : l.bores) if (t.before > 0.1f && !out.tunnels.empty()) out.tunnels.back().y = on_map(t.b); else out.tunnels.push_back({ on_map(t.a), on_map(t.b) });      // (one tunnel may be of several pieces)
        for (const auto& t : l.bridges) { out.bridges.push_back({ on_map(t.a), on_map(t.b) }); out.waters.push_back(double(t.water) + o.y); }
    }
    if (out.p.size() < 9) { err = dir + " holds no road that could be kept"; return false; }
    return true;
}

bool make(const std::string& folder, const std::string& from, const std::string& to, std::string id, float wl, Made& out, std::string* error, const std::vector<glm::dvec3>& free, const std::vector<Via>& via) {
    out = Made{};
    const auto no = [&](const std::string& s) { if (error) *error = s; return false; };
    std::string err, text; bool gone = false;
    const std::string root = folder + "/root.sectors";
    sr::Node reg;
    if (!sr::read_address(root, text, gone, &err)) return no(root + ": " + (gone ? "not there" : err));
    if (!sr::parse(text, root, {}, reg, &err)) return no(root + ", " + err);

    // ---- the two ends
    Side S[2];
    std::vector<std::pair<int, bool>> ends[2];
    for (int k = 0; k < 2; ++k) {
        const std::vector<std::string> w = words(k ? to : from, ':');
        if (w[0] == "home") {
            if (w.size() < 2 || !read_home(w[1], wl, S[k], err)) return no(err.empty() ? "home:<package>/<road>" : err);
            S[k].name = w[0]; ends[k].push_back({ 0, true });
            continue;
        }
        const auto e = std::find_if(reg.entries.begin(), reg.entries.end(), [&](const sr::Entry& q) { return q.what == sr::Entry::Place && q.id == w[0]; });
        if (e == reg.entries.end()) return no(root + " names no place " + w[0]);
        if (e->hosted()) return no(w[0] + " is kept at " + e->from + ": get a copy of its folder and name that while the road is made");
        if (!read_side(e->from, wl, S[k], err)) return no(err);
        S[k].name = w[0];
        const bool cars = std::any_of(S[k].roads.begin(), S[k].roads.end(), [](const Line& l) { return l.cars > 0 && !l.loop; });
        for (size_t i = 0; i < S[k].roads.size(); ++i) {
            const Line& l = S[k].roads[i];
            if (l.loop || l.p.size() < 3 || (w.size() > 1 ? l.name != w[1] : cars && l.cars == 0)) continue;
            for (const bool last : { false, true }) if (w.size() < 3 || (w[2] == "last") == last) ends[k].push_back({ int(i), last });
        }
        if (ends[k].empty()) return no(w[0] + " has no road with an end" + (w.size() > 1 ? " named " + w[1] : ""));
    }
    double best = 1e30;
    std::pair<int, bool> pick[2];
    for (const auto& a : ends[0]) for (const auto& b : ends[1]) {
        S[0].road = a.first; S[0].last = a.second; S[1].road = b.first; S[1].last = b.second;
        const glm::dvec3 p = S[0].end(), q = S[1].end();
        // (a road that ends on the place's own yard is joined there only when it has no other end)
        const double yard = (std::hypot(p.x, p.z) < S[0].grounds() ? 1.0e5 : 0.0) + (std::hypot(q.x, q.z) < S[1].grounds() ? 1.0e5 : 0.0);
        const double d = globe::ground_distance(S[0].W.point(p.x, p.z), S[1].W.point(q.x, q.z)) + yard;
        if (d < best) { best = d; pick[0] = a; pick[1] = b; }
    }
    for (int k = 0; k < 2; ++k) { S[k].road = pick[k].first; S[k].last = pick[k].second; }
    { const glm::dvec3 p = S[0].end(), q = S[1].end(); best = globe::ground_distance(S[0].W.point(p.x, p.z), S[1].W.point(q.x, q.z)); }
    if (best > kLongest) return no("the two roads end " + std::to_string(int(best / 1000.0)) + " km apart: the most is 60");
    if (id.empty()) id = S[0].name + "-" + S[1].name;
    out.straight = best;

    std::vector<Side> passed;      // (the places whose ground it goes over on its way: `via`)
    for (const Via& q : via) if (!q.place.empty() && std::none_of(passed.begin(), passed.end(), [&](const Side& s) { return s.name == q.place; })) {
        const auto e = std::find_if(reg.entries.begin(), reg.entries.end(), [&](const sr::Entry& r) { return r.what == sr::Entry::Place && r.id == q.place; });
        if (e == reg.entries.end() || e->hosted()) return no(root + " names no place " + q.place + " kept here");
        passed.emplace_back(); passed.back().name = q.place;
        if (!read_side(e->from, wl, passed.back(), err, false)) return no(err);
    }

    // ---- one flat map for both: metres east and south of the point halfway; heights over the sea
    Land M;
    const auto stand = [&](const Side& s) { const glm::dvec3 e = s.end(); return s.W.point(e.x, e.z); };
    { const glm::dvec2 h = globe::home_az(glm::normalize(stand(S[0]) + stand(S[1]))); M.stand({ h.x, 0.0, h.y }, wl); }
    const auto high = [&](const glm::dvec3& q) {
        const glm::dvec2 h = globe::home_az(q);
        // (near home the level's own land: its volcano, its roads' beds)
        double y = std::max(std::abs(h.x), std::abs(h.y)) < 9000.0 ? double(world_ground_height(float(h.x), float(h.y), wl, 9)) : double(world_ground_at(q, wl, 9));
        if (std::max(std::abs(h.x), std::abs(h.y)) < 9000.0) y = double(wc::carve(wc::rivers(), float(y), glm::vec2(h)));      // (and its rivers' valleys: they are cut when a game begins)
        for (const Side& s : S) if (!s.level && globe::ground_distance(q, s.W.G) < 3000.0) y = double(s.W.R.ground(float(y), float(h.x), float(h.y)));
        for (const Side& s : passed) if (globe::ground_distance(q, s.W.G) < 3000.0) y = double(s.W.R.ground(float(y), float(h.x), float(h.y)));
        for (const Side& s : S) if (globe::ground_distance(q, s.W.G) < 3000.0) y += s.W.own.at(q);
        for (const Side& s : passed) if (globe::ground_distance(q, s.W.G) < 3000.0) y += s.W.own.at(q);
        return y;
    };
    const auto land = [&](double x, double z) { return high(M.point(x, z)); };
    std::vector<Line> theirs;                     // (both places' roads on this map)
    Field near_them, near_home;
    for (const Side& s : S) for (Line l : s.roads) {
        for (glm::vec3& p : l.p) { const glm::dvec2 q = M.local(s.W.point(p.x, p.z)); p = { float(q.x), float(s.W.at.y + double(p.y)), float(q.y) }; }
        (s.level ? near_home : near_them).add(l, sector_roads::kGroundReach);
        if (!s.level) theirs.push_back(std::move(l));
    }
    // ... and the other roads between places, as they lie
    std::vector<glm::dvec2> starts;               // (where they begin and end)
    for (const sr::Entry& q : reg.entries) if (q.what == sr::Entry::Road && q.id.rfind(id + "-", 0) != 0 && !q.hosted()) {
        Side o; std::string w;
        if (!read_side(q.from, wl, o, w)) return no(w);
        if (globe::ground_distance(o.W.G, M.G) > 0.5 * best + 20000.0) continue;
        for (Line l : o.roads) {
            for (glm::vec3& p : l.p) { const glm::dvec2 at = M.local(o.W.point(p.x, p.z)); p = { float(at.x), float(o.W.at.y + double(p.y)), float(at.y) }; }
            near_them.add(l, sector_roads::kGroundReach); starts.push_back(glm::dvec2(flat(l.p.front()))); starts.push_back(glm::dvec2(flat(l.p.back())));
        }
    }
    Ask ask;
    glm::dvec2 e[2], d[2];
    for (int k = 0; k < 2; ++k) {
        const glm::dvec3 p = S[k].end(); const glm::dvec2 w = S[k].out_of();
        e[k] = M.local(S[k].W.point(p.x, p.z)); d[k] = glm::normalize(M.local(S[k].W.point(p.x + w.x * 10.0, p.z + w.y * 10.0)) - e[k]);
    }
    // (a turning place is left on the side the other lies on, but not beside the road that comes into it)
    for (int k = 0; k < 2; ++k) if (S[k].roads[size_t(S[k].road)].turn) {
        const double in = double(sector_roads::kTurnOut), most = std::cos(1.2);
        const glm::dvec2 c = e[k] - d[k] * in, back = -d[k], side(-back.y, back.x);
        glm::dvec2 u = glm::normalize(e[1 - k] - c);
        if (glm::dot(u, back) > most) u = back * most + side * ((glm::dot(u, side) < 0.0 ? -1.0 : 1.0) * std::sin(1.2));
        // (nor where another road leaves it already)
        for (int step = 0; step <= 36; ++step) {
            const double t = (step % 2 ? -1.0 : 1.0) * 0.0873 * double((step + 1) / 2); const glm::dvec2 v(u.x * std::cos(t) - u.y * std::sin(t), u.x * std::sin(t) + u.y * std::cos(t));
            bool free = glm::dot(v, back) <= most + 1e-3;
            for (const glm::dvec2& s : starts) if (glm::distance(s, c) < in + 6.0) free = free && glm::dot(glm::normalize(s - c), v) < std::cos(0.95);
            if (free) { u = v; break; }
        }
        d[k] = u; e[k] = c + u * in;
    }
    // what it keeps clear of: the planet's own villages, other places of the register, and the two places themselves but where it joins them
    struct Disc { glm::dvec2 c; double r; };
    std::vector<Disc> discs; std::vector<std::pair<Disc, Side>> others;
    constexpr double kClear = 30.0;      // (m from another place's outline: the ground round it goes over into the land there)
    const double around = 0.5 * best + std::max(1200.0, 0.35 * best);
    if (const res::Blob b = res::read("asset:kits/village/kit.txt"); b.ok) {
        const settlements::Kit kit = settlements::parse_kit(b.text());
        std::vector<sector::Id> cells; sector::cover(M.G, around, settlements::kLevel, cells);
        for (const sector::Id c : cells) {
            const sr::Entry* q = sr::of_sector(reg.entries, c);
            settlements::Village v;
            if ((q && q->what != sr::Entry::Village) || !kit.ok() || !settlements::find(c, wl, kit, v, q ? q->wish : settlements::Wish{})) continue;
            const double r = std::max(glm::length(glm::dvec2(v.ground.x, v.ground.y)), glm::length(glm::dvec2(v.ground.z, v.ground.w)));
            discs.push_back({ M.local(v.G), r + 60.0 });
        }
    }
    for (const sr::Entry& q : reg.entries) if (q.what == sr::Entry::Place && q.id != S[0].name && q.id != S[1].name && std::none_of(passed.begin(), passed.end(), [&](const Side& s) { return s.name == q.id; })) {
        Side o; std::string w;
        if (!q.hosted() && read_side(q.from, wl, o, w, false)) {      // (by its own size: a road may begin beside a place - 2026-12-29; and by its outline, not a circle round it: one passes a town's edge - 2026-12-30)
            if (o.beside(glm::dvec2(o.W.at.x, o.W.at.z)) > 1e8) discs.push_back({ M.local(o.W.G), std::min(400.0, o.grounds() + 40.0) });
            else others.push_back({ { M.local(o.W.G), o.grounds() + kClear }, std::move(o) });
        }
        else if (globe::ground_distance(sector::centre(q.sector), M.G) < around + 5000.0) discs.push_back({ M.local(sector::centre(q.sector)), 700.0 });
    }
    for (const Side& s : S) {
        discs.push_back({ M.local(s.W.G), s.grounds() });
    }
    for (const glm::dvec3& f : free) { Land o; o.stand({ f.x, 0.0, f.y }, wl); discs.push_back({ M.local(o.G), f.z }); }
    ask.a = e[0]; ask.b = e[1]; ask.da = d[0]; ask.db = d[1]; ask.height = land; ask.water = double(wl) + 1.2;
    ask.shut = [&](double x, double z) {
        const glm::dvec2 p(x, z);
        if (glm::distance(p, e[0]) < 130.0 || glm::distance(p, e[1]) < 130.0) return false;
        for (const Disc& q : discs) if (glm::distance(p, q.c) < q.r) return true;
        for (const auto& [q, o] : others) if (glm::distance(p, q.c) < q.r && o.beside(globe::home_az(M.point(x, z))) < kClear) return true;
        float o, y; if (near_them.near_edge(float(x), float(z), o, y) && o < 20.0f) return true;
        const glm::dvec2 h = globe::home_az(M.point(x, z));      // (the level's other roads, and its volcano's lava)
        return (S[0].level || S[1].level) && std::max(std::abs(h.x), std::abs(h.y)) < 9000.0 && (highway::distance(float(h.x), float(h.y)) < 45.0f || volcano::sample(float(h.x), float(h.y)).road < 45.0f || volcano::touches_lava(float(h.x), float(h.y), 14.0f));
    };
    // the level's rivers: how high their water stands at a point, its wet bank with it; -1e9: none there
    const auto river = [&](double x, double z) {
        const glm::dvec2 h = globe::home_az(M.point(x, z)); if (std::max(std::abs(h.x), std::abs(h.y)) > 9000.0) return -1e9;
        const wc::At A = wc::at(wc::rivers(), glm::vec2(h)); return A.on && A.dist < wc::wet_reach(A) + 1.5f ? double(A.surf) : -1e9;
    };
    // does the land between them rise more than a road goes over as it lies? Then a mountain road (mountain_way.h)
    double rise = 0.0;
    for (int i = 1; i < 200; ++i) { const glm::dvec2 p = glm::mix(e[0], e[1], i / 200.0); rise = std::max(rise, land(p.x, p.y) - std::max(land(e[0].x, e[0].y), land(e[1].x, e[1].y))); }
    const bool mountain = rise > 150.0 || !via.empty();
    std::vector<glm::dvec2> way;
    mountain_way::Way over;
    double edge_y[2] = {};
    if (!mountain) { const auto shut = ask.shut; ask.shut = [&river, shut](double x, double z) { return shut(x, z) || river(x, z) > -1e8; }; }      // (find_way builds no bridges)
    if (mountain) {
        mountain_way::Ask q; q.a = e[0]; q.b = e[1]; q.da = d[0]; q.db = d[1]; q.height = land; q.shut = ask.shut; q.water = ask.water; q.river = river;
        for (int k = 0; k < 2; ++k) {      // (its middle, at the height of the road it goes on from)
            const Line& o = S[k].roads[size_t(S[k].road)];
            float dist = 0.0f, y = 0.0f;
            if (S[k].level) y = float(S[k].W.at.y); else { Field f; for (const Line& l : theirs) f.add(l, 8.0f); const glm::dvec2 in = e[k] - d[k] * 1.0; y = f.near_edge(float(in.x), float(in.y), dist, y) ? y + sector_roads::kCrown : float(S[k].W.at.y + S[k].end().y) + o.crown_b; }
            edge_y[k] = double(y);
        }
        q.ya = edge_y[0]; q.yb = edge_y[1];
        std::vector<double> joints;
        for (const Via& p : via) {      // (one stretch after another, each going on as the one before ended)
            if (p.keep) {
                if (!over.p.empty()) return no("`keep` comes first");
                const glm::dvec2 to = M.local(globe::to_planet(globe::Chart{}, p.x, p.z));
                if (!laid_now(folder + "/" + id, wl, [&](const glm::dvec3& G) { return M.local(G); }, S[0].level, over, err)) return no(err);
                size_t k = 0; for (size_t i = 0; i < over.p.size(); ++i) if (glm::distance(over.p[i], to) < glm::distance(over.p[k], to)) k = i;
                if (k < 8 || glm::distance(over.p[k], to) > 200.0) return no("the road that is there now does not come by the point it is kept up to");
                over.p.resize(k + 1); over.y.resize(k + 1); over.metres = 0.0; for (size_t i = 1; i <= k; ++i) { over.metres += glm::distance(over.p[i], over.p[i - 1]); over.up += std::max(0.0, over.y[i] - over.y[i - 1]); over.highest = std::max(over.highest, over.y[i]); over.steepest = std::max(over.steepest, std::abs(over.y[i] - over.y[i - 1]) / std::max(0.5, glm::distance(over.p[i], over.p[i - 1]))); }
                const auto past = [&](const glm::dvec2& t) { return t.y > over.metres; };
                if (std::any_of(over.tunnels.begin(), over.tunnels.end(), [&](const glm::dvec2& t) { return t.x < over.metres && past(t); }) || std::any_of(over.bridges.begin(), over.bridges.end(), [&](const glm::dvec2& t) { return t.x < over.metres && past(t); })) return no("it is kept up to a tunnel or a bridge: name a point before or behind it");
                while (!over.tunnels.empty() && past(over.tunnels.back())) over.tunnels.pop_back();
                while (!over.bridges.empty() && past(over.bridges.back())) { over.bridges.pop_back(); over.waters.pop_back(); }
                for (const double R : mountain_way::radii(over.p, 3)) over.tightest = std::min(over.tightest, R);
                for (size_t i = 0; i <= k; ++i) over.off.push_back(land(over.p[i].x, over.p[i].y) - over.y[i]);
                { double u = 0.0; for (size_t i = 0; i <= k; ++i) { if (i) u += glm::distance(over.p[i], over.p[i - 1]); for (const glm::dvec2& t : over.tunnels) if (u > t.x && u < t.y) over.off[i] = 0.0; } }
                q.a = over.p.back(); q.da = glm::normalize(over.p[k] - over.p[k - 4]); q.ya = over.y.back(); joints.push_back(over.metres);
                out.said.push_back("the road that was there stays for its first " + std::to_string(int(over.metres)) + " m");
                continue;
            }
            const glm::dvec3 g = globe::to_planet(globe::Chart{}, p.x, p.z); const double t = glm::radians(p.deg);
            const glm::dvec2 at = M.local(g), on = p.straight ? glm::normalize(at - q.a) : glm::normalize(M.local(globe::to_planet(globe::Chart{}, p.x + 10.0 * std::sin(t), p.z - 10.0 * std::cos(t))) - at);
            mountain_way::Way leg; mountain_way::Ask to = q; to.b = at; to.db = -on; to.yb = land(at.x, at.y) + 0.2;
            if (!(p.straight ? mountain_way::straight(to, leg, &err) : mountain_way::find(to, leg, &err))) return no("to " + (p.place.empty() ? "the point it has to go through" : p.place) + ": " + err);
            mountain_way::append(over, leg); q.a = at; q.da = on; q.ya = to.yb; joints.push_back(over.metres);
            out.said.push_back("through " + (p.place.empty() ? std::to_string(int(p.x)) + " " + std::to_string(int(p.z)) : p.place) + " at " + std::to_string(int(leg.metres)) + " m of it, " + std::to_string(int(to.yb)) + " m high");
        }
        { mountain_way::Way leg; if (!mountain_way::find(q, leg, &err)) return no(err); mountain_way::append(over, leg); }
        for (const double at : joints) mountain_way::ease(over, at);
        char b[300]; std::snprintf(b, sizeof(b), "over the mountains: a pass of %.0f m, %.0f m up in all, steepest %.1f %%, %d hairpins, tightest bend %.0f m (%.0f m by its tunnels), cut up to %.1f m, banks up to %.1f m", over.highest, over.up, 100.0 * over.steepest, over.hairpins, over.tightest, std::min(over.mouths, 9999.0), over.cut, over.fill);
        out.said.push_back(b);
        if (over.off.size() == over.p.size()) {      // (where: to look at it, or to lead it elsewhere with `via` and `free`)
            size_t deep = 0, high_ = 0; std::vector<double> s(over.p.size(), 0.0);
            for (size_t i = 1; i < over.p.size(); ++i) { s[i] = s[i - 1] + glm::distance(over.p[i], over.p[i - 1]); if (std::none_of(over.bridges.begin(), over.bridges.end(), [&](const glm::dvec2& t) { return s[i] > t.x - 20.0 && s[i] < t.y + 20.0; }) && over.off[i] < over.off[high_]) high_ = i; if (over.off[i] > over.off[deep]) deep = i; }
            std::snprintf(b, sizeof(b), "its deepest cut (%.0f m) at %.0f m, its highest bank (%.0f m) at %.0f m", over.off[deep], s[deep], -over.off[high_], s[high_]); out.said.push_back(b);
        }
        for (size_t i = 0; i < over.bridges.size(); ++i) { std::snprintf(b, sizeof(b), "a bridge of %.0f m at %.0f m, the water at %.1f m", over.bridges[i].y - over.bridges[i].x, over.bridges[i].x, over.waters[i]); out.said.push_back(b); }
    } else if (!find_way(ask, way, &err)) return no(err);

    // ---- the road along it, at the two roads' heights where it meets them
    sector_roads::Road r;
    r.name = id; r.width = std::max({ kWidth, 2.0f * S[0].roads[size_t(S[0].road)].half, 2.0f * S[1].roads[size_t(S[1].road)].half }); r.middle = r.edges = true; r.cars = 1;      // (as steep as a road for cars may be)
    Line L;
    std::vector<double> s;
    if (mountain) {
        L.name = id; L.half = 0.5f * kWidth; L.worn = true; L.s0 = road_wear::first_metre(id.c_str()); L.posts = 50.0f;
        for (int k = 0; k < 2; ++k) if (S[k].level) (k ? L.crown_b : L.crown_a) = S[k].roads[0].crown_b;
        const std::vector<double> R = mountain_way::radii(over.p, 3);
        std::vector<float> w(over.p.size(), 0.0f);
        for (size_t i = 0; i < w.size(); ++i) w[i] = R[i] < 45.0 ? std::min(1.3f, float(20.0 / R[i])) : 0.0f;      // (wider in a sharp bend)
        for (int pass = 0; pass < 40; ++pass) { std::vector<float> t = w; for (size_t i = 1; i + 1 < w.size(); ++i) t[i] = std::max(w[i], 0.0f) * 0.4f + 0.3f * (w[i - 1] + w[i + 1]); w = std::move(t); }
        double all = 0.0; for (size_t i = 1; i < over.p.size(); ++i) all += glm::distance(over.p[i], over.p[i - 1]);
        double u = 0.0;
        for (size_t i = 0; i < over.p.size(); ++i) {
            if (i) u += glm::distance(over.p[i], over.p[i - 1]);
            const float lift = S[0].level ? 0.012f * (1.0f - smooth(float(u / 6.0))) : 0.0f;
            L.p.push_back({ float(over.p[i].x), float(over.y[i]) - L.crown(float(u), float(all)) + lift, float(over.p[i].y) }); L.w.push_back(L.half + (w[i] < 0.03f ? 0.0f : w[i]));
        }
        for (int k = 0; k < 2; ++k) if (!S[k].level) {      // (onto the turning place it ends at: a hair under its surface)
            const glm::dvec2 q = e[k] - d[k] * 1.8; const glm::vec3 p(float(q.x), float(edge_y[k]) - sector_roads::kCrown - 0.02f, float(q.y));
            if (k) { L.p.push_back(p); L.w.push_back(L.half); } else { L.p.insert(L.p.begin(), p); L.w.insert(L.w.begin(), L.half); }
        }
    } else {
    const double kIn = double(sector_roads::kTurnOut);
    for (int k = 0; k < 2; ++k) if (S[k].roads[size_t(S[k].road)].turn) {      // (a turning place: it starts from inside, and is cut off at the edge)
        const glm::dvec2 q = e[k] - d[k] * kIn; if (k) way.push_back(q); else way.insert(way.begin(), q);
    } else for (const double back : { 12.0, 24.0 }) {      // (a road that just ends: it starts on that road and runs on as it does, in line and in slope; that part is cut off below)
        const auto& p = S[k].roads[size_t(S[k].road)].p; size_t i = 0; double m = 0.0;
        const auto at = [&](size_t j) { return flat(S[k].last ? p[p.size() - 1 - j] : p[j]); };
        while (i + 1 < p.size() && m < back) { m += double(glm::distance(at(i), at(i + 1))); ++i; }
        const glm::dvec2 q = M.local(S[k].W.point(double(at(i).x), double(at(i).y))); if (k) way.push_back(q); else way.insert(way.begin(), q);
    }
    for (const glm::dvec2& p : way) r.via.push_back(glm::vec2(p));
    std::vector<Line> v;
    if (!sector_roads::build({ r }, [&](glm::vec2 q) { return float(land(double(q.x), double(q.y))); }, v, out.said, &err, &theirs)) return no(err);
    L = std::move(v[0]);
    L.cars = 0;
    for (int k = 0; k < 2; ++k) if (!S[k].roads[size_t(S[k].road)].turn) {      // (a road that just ends: from its last cut on, without a gap)
        const glm::dvec3 p = S[k].end(); const glm::vec3 q(float(e[k].x), float(S[k].W.at.y + p.y), float(e[k].y));
        if (k == 0) { while (L.p.size() > 4 && glm::dot(glm::dvec2(flat(L.p[0]) - flat(q)), d[0]) < 0.5) { L.p.erase(L.p.begin()); L.w.erase(L.w.begin()); } L.p.insert(L.p.begin(), q); L.w.insert(L.w.begin(), L.half); }
        else { while (L.p.size() > 4 && glm::dot(glm::dvec2(flat(L.p.back()) - flat(q)), d[1]) < 0.5) { L.p.pop_back(); L.w.pop_back(); } L.p.push_back(q); L.w.push_back(L.half); }
    }
    }
    s.assign(L.p.size(), 0.0);
    for (size_t i = 1; i < s.size(); ++i) s[i] = s[i - 1] + double(glm::distance(L.p[i], L.p[i - 1]));
    out.metres = s.back();
    for (int k = 0; k < 2; ++k) if (const Line& o = S[k].roads[size_t(S[k].road)]; !o.turn)      // (as wide as the road it goes on from, where it does)
        for (size_t i = 0; i < s.size(); ++i) L.w[i] = glm::mix(o.half, L.w[i], smooth(float((k ? s.back() - s[i] : s[i]) / 40.0)));

    for (int k = 0; k < 2; ++k) if (S[k].roads[size_t(S[k].road)].turn) L.calm.push_back(L.s0 + float(k ? s.back() - 8.0 : 8.0));      // (as it was laid while it lies on the other's turning circle: the two are one surface there)

    // ---- the ground made for it: `whole` is the road in one, so that where two of its legs lie one over the other the ground goes from the
    // one to the other, whichever pieces they are of
    // (not where it goes through the mountain: nothing is dug there, and behind a portal the land begins again at the top of its wall)
    // (the planner's metres are the map's; along the road they are longer, by a score of metres after a mountain)
    std::vector<double> on_map(over.p.size(), 0.0); for (size_t i = 1; i < on_map.size(); ++i) on_map[i] = on_map[i - 1] + glm::distance(over.p[i], over.p[i - 1]);
    const auto along = [&](double u) { const size_t k = size_t(std::clamp<ptrdiff_t>(std::lower_bound(on_map.begin(), on_map.end(), u) - on_map.begin(), 1, ptrdiff_t(on_map.size()) - 1)), f = S[0].level ? 0 : 1;
        return glm::mix(s[f + k - 1], s[f + k], std::clamp((u - on_map[k - 1]) / std::max(1e-9, on_map[k] - on_map[k - 1]), 0.0, 1.0)); };
    if (mountain) for (const glm::dvec2& t : over.tunnels) L.bores.push_back({ float(along(t.x)), float(along(t.y)), true, true, 0.0f, 0.0f, tunnel_name(S[1].level ? S[0].name : S[1].name) });
    if (mountain) for (size_t i = 0; i < over.bridges.size(); ++i) L.bridges.push_back({ float(along(over.bridges[i].x)), float(along(over.bridges[i].y)), float(over.waters[i]) });
    Field whole; whole.blend = mountain; for (const Line& o : sector_roads::ground_parts(L, sector_roads::kPortalBack)) whole.add(o, sector_roads::kGroundReach);
    whole.mouths = sector_roads::mouths(L);
    // Earth over the tube: where the slope behind a portal is lower than the tube's back - the road turns along it in there - it is heaped up
    // (the ground's own turf hung through the vault). How high it has to be at a point, 0: no matter.
    Field tubes; for (const Line& o : sector_roads::bored_parts(L)) tubes.add(o, 14.0f);
    const auto back_of_tube = [&](double mx, double mz) {
        float e, y; if (tubes.empty() || !tubes.near_edge(float(mx), float(mz), e, y)) return -1e9f;
        for (const sector_roads::Mouth& m : whole.mouths) { const glm::vec2 q(float(mx) - m.at.x, float(mz) - m.at.z); if (glm::dot(q, m.in) < sector_roads::kPortalBack && glm::length(q) < 40.0f) return -1e9f; }
        return y + sector_roads::kTubeTop + 1.5f - 0.85f * std::max(e - 1.8f, 0.0f);
    };
    const auto delta = [&](double mx, double mz, float dq) {
        float w = 1.0f, e2, y2;
        if (near_them.near_edge(float(mx), float(mz), e2, y2)) w = smooth((e2 - dq) / 4.0f + 0.5f);      // (the ground at the places' own roads is theirs)
        if (near_home.near_edge(float(mx), float(mz), e2, y2)) w = std::min(w, smooth((e2 - dq) / 3.0f));      // (a road of the level lies in the ground: that stays whole to its very end)
        const float cut = w <= 0.0f ? 0.0f : w * sector_roads::ground_delta(whole, float(mx), float(mz), float(sector_roads::crest(whole, land, mx, mz))), back = back_of_tube(mx, mz);
        return back < -1e8f ? cut : std::max(cut, back - float(land(mx, mz)));
    };
    if (mountain) {      // ---- what stands beside it (sector_roads.h Rail, Board)
        const std::vector<double> R = mountain_way::radii(over.p, 3);
        const size_t shift = S[0].level || S[0].roads[size_t(S[0].road)].turn == false ? 0 : 1, m = over.p.size();
        const auto beside = [&](size_t i, double out_by) {      // (at the over.p[i], so far outside its right edge; negative: its left)
            const glm::dvec2 a = over.p[i ? i - 1 : 0], b = over.p[std::min(i + 1, m - 1)], d = glm::normalize(b - a), right(-d.y, d.x);
            return over.p[i] + right * (out_by + (out_by < 0.0 ? -1.0 : 1.0) * double(L.w[i + shift]));
        };
        const auto bend = [&](size_t i) {      // (1: it turns right there)
            const glm::dvec2 a = over.p[i] - over.p[i >= 3 ? i - 3 : 0], b = over.p[std::min(i + 3, m - 1)] - over.p[i]; return a.x * b.y - a.y * b.x > 0.0 ? 1.0 : -1.0;
        };
        std::vector<uint8_t> need[2]; need[0].assign(m, 0); need[1].assign(m, 0);
        const auto look = [&](size_t from) { for (size_t i = from; i < m; i += 16) for (size_t j = i; j < std::min(i + 2, m); ++j) for (int e = 0; e < 2; ++e) {
            const double side = e ? 1.0 : -1.0, y = double(L.p[j + shift].y);
            const auto drop = [&](double out_by) { const glm::dvec2 q = beside(j, side * out_by); float dq, y2; double g = land(q.x, q.y); if (whole.near_edge(float(q.x), float(q.y), dq, y2)) g += double(delta(q.x, q.y, dq)); return y - g; };
            const double a = drop(3.5), b = drop(7.0), c = drop(12.0);
            const bool outside = R[j] < 60.0 && bend(j) * side < 0.0;      // (where a car that goes too fast ends up)
            const float u = float(s[j + shift]);
            if (std::any_of(L.bores.begin(), L.bores.end(), [&](const sector_roads::Bore& t) { return u > t.a - 12.0f && u < t.b + 12.0f; })) { need[e][j] = 0; continue; }
            if (sector_roads::bridged(L, u)) { need[e][j] = 0; continue; }
            if (std::any_of(L.bridges.begin(), L.bridges.end(), [&](const sector_roads::Bridge& t) { return u > t.a - 26.0f && u < t.b + 26.0f; })) { need[e][j] = 1; continue; }      // (up to its walls)
            need[e][j] = a > 1.9 || b > 3.2 || c > 5.2 || (outside && b > 1.1) ? 1 : 0;
        } };
        { std::vector<std::future<void>> all; for (size_t k = 0; k < 8; ++k) all.push_back(std::async(std::launch::async, look, 2 * k)); for (auto& q : all) q.get(); }
        const auto at_m = [&](size_t i) { return float(s[i + shift]); };
        for (int e = 0; e < 2; ++e) {
            std::vector<uint8_t>& v = need[e];
            for (size_t i = 0; i < m; ++i) if (v[i] == 1) for (size_t j = i + 1; j < m && s[j + shift] - s[i + shift] < 30.0; ++j) if (v[j] == 1) { for (size_t k = i + 1; k < j; ++k) if (!v[k]) v[k] = 1; }      // (no gaps under 30 m)
            for (size_t i = 0; i < m;) {
                if (!v[i]) { ++i; continue; }
                size_t j = i; while (j + 1 < m && v[j + 1]) ++j;
                float a = at_m(i) - 10.0f, b = at_m(j) + 10.0f; bool ends_a = true, ends_b = true;
                for (const sector_roads::Bridge& t : L.bridges) { if (a < t.b && b > t.b) { a = t.b + 0.1f; ends_a = false; } else if (b > t.a && a < t.a) { b = t.a - 0.1f; ends_b = false; } }
                if (b - a > (ends_a && ends_b ? 34.0f : 12.0f) && a > 25.0f && b < float(s.back()) - 25.0f) L.rails.push_back({ e ? 1.0f : -1.0f, a, b, ends_a, ends_b });

                i = j + 1;
            }
        }
        for (size_t i = 0; i < m;) {      // (arrows through every bend under 32 m that turns more than 60 degrees)
            if (R[i] > 32.0) { ++i; continue; }
            size_t j = i; double turned = 0.0; const double way_of = bend(i);
            while (j + 1 < m && R[j + 1] < 32.0 && bend(j + 1) == way_of) { ++j; turned += double(s[j + shift] - s[j + shift - 1]) / R[j]; }
            if (turned > 1.05) { const float a = at_m(i), b = at_m(j); const int k = std::max(2, int((b - a) / 9.0f)); for (int q = 0; q <= k; ++q) L.boards.push_back({ float(-way_of), a + (b - a) * float(q) / float(k) }); }
            i = j + 1;
        }
        double railed = 0.0; for (const auto& q : L.rails) railed += double(q.b - q.a);
        out.said.push_back(std::to_string(L.rails.size()) + " guard rails, " + std::to_string(int(railed)) + " m in all; " + std::to_string(L.boards.size()) + " arrow boards");
    }

    // ---- its pieces
    const int n = std::max(1, int(std::lround(s.back() / kPiece)));
    struct Piece { size_t a = 0, b = 0; Field f; Land W; Line l; };
    std::vector<std::unique_ptr<Piece>> P;
    for (int k = 0; k < n; ++k) {
        auto q = std::make_unique<Piece>();
        q->a = k ? P.back()->b : 0;
        double cut = s.back() * double(k + 1) / double(n);      // (not at a tunnel's mouth: the portal and its sign are one piece's)
        for (const auto& t : L.bores) for (const double at : { double(t.a), double(t.b) }) if (std::abs(cut - at) < 60.0) cut = at + (cut < at ? -60.0 : 60.0);
        for (const auto& t : L.bridges) if (cut > double(t.a) - 40.0 && cut < double(t.b) + 40.0) cut = double(t.a) - 40.0;      // (a bridge is one piece's)
        q->b = k + 1 == n ? s.size() - 1 : size_t(std::lower_bound(s.begin(), s.end(), cut) - s.begin());
        Line m = L; m.p.assign(L.p.begin() + ptrdiff_t(q->a), L.p.begin() + ptrdiff_t(q->b) + 1); m.w.assign(L.w.begin() + ptrdiff_t(q->a), L.w.begin() + ptrdiff_t(q->b) + 1);
        q->f.add(m, sector_roads::kGroundReach);
        const size_t mid = size_t(std::lower_bound(s.begin(), s.end(), 0.5 * (s[q->a] + s[q->b])) - s.begin());
        const glm::dvec2 h = globe::home_az(M.point(L.p[mid].x, L.p[mid].z));
        q->W.stand({ std::round(h.x * 100.0) / 100.0, std::round((double(L.p[mid].y) - double(sector_roads::kOver)) * 1000.0) / 1000.0, std::round(h.y * 100.0) / 100.0 }, wl);
        const auto own = [&](const glm::vec3& p) { const glm::dvec2 e2 = q->W.local(M.point(p.x, p.z)); return glm::vec3(float(e2.x), float(double(p.y) - q->W.at.y), float(e2.y)); };
        q->l = m; q->l.name = "road";
        for (glm::vec3& p : q->l.p) p = own(p);
        if (q->a > 0) q->l.before = own(L.p[q->a - 1]);
        if (q->b + 1 < L.p.size()) q->l.after = own(L.p[q->b + 1]);
        // (its paint, its patches and its settling go on where the piece before it stopped - but begin again every kRound metres: the model's
        // coordinates are floats. There it lies as it was laid, on both sides)
        const float from = float(s[q->a]), to = float(s[q->b]), off = kRound * std::floor(from / kRound);
        q->l.s0 = L.s0 + from - off;
        q->l.calm.clear(); for (const float c : L.calm) if (c - L.s0 > from - 30.0f && c - L.s0 < to + 30.0f) q->l.calm.push_back(c - off);
        if (k && off != kRound * std::floor(float(s[P.back()->a]) / kRound)) { q->l.calm.push_back(q->l.s0); P.back()->l.calm.push_back(P.back()->l.s0 + float(s[P.back()->b] - s[P.back()->a])); }
        if (k) q->l.crown_a = sector_roads::kCrown;
        if (k + 1 < n) q->l.crown_b = sector_roads::kCrown;
        q->l.rails.clear(); q->l.boards.clear(); q->l.bores.clear(); q->l.bridges.clear();
        for (const auto& w : L.bridges) if (w.a >= from && w.b <= to) q->l.bridges.push_back({ w.a - from, w.b - from, float(double(w.water) - q->W.at.y) });
        for (const auto& w : L.bores) if (w.b > from + 0.5f && w.a < to - 0.5f) q->l.bores.push_back({ std::max(w.a - from, 0.0f), std::min(w.b, to) - from, w.a >= from, w.b <= to, std::max(from - w.a, 0.0f), std::max(w.b - to, 0.0f), w.name });
        for (const auto& w : L.rails) if (w.b > from + 0.5f && w.a < to - 0.5f) q->l.rails.push_back({ w.side, std::max(w.a - from, 0.0f), std::min(w.b, to) - from, w.a >= from, w.b <= to });
        for (const auto& w : L.boards) if (w.at >= from && w.at < to) q->l.boards.push_back({ w.side, w.at - from });
        P.push_back(std::move(q));
    }
    const std::string of = id + ": the road from " + S[0].name + " to " + S[1].name;
    const std::string begin = "# --- " + of + " (made by `vibe_sectors link`: change it by making it again)", end = "# --- to here (" + id + ")";
    std::string lines;
    std::unordered_map<uint64_t, std::vector<region::Tile>> made;
    std::vector<std::vector<std::string>> grounds(static_cast<size_t>(n)); std::vector<std::string> bad(static_cast<size_t>(n));
    const auto ground_of = [&](int k) {
        Piece& q = *P[size_t(k)];
        const std::string pid = id + "-" + std::to_string(k + 1), dir = folder + "/" + id + "/" + std::to_string(k + 1);
        std::error_code ec; fs::create_directories(fs::u8path(dir), ec);
        double half = 0.0;
        for (const glm::vec3& p : q.l.p) half = std::max({ half, std::abs(double(p.x)), std::abs(double(p.z)) });
        half += double(q.l.half) + double(sector_roads::kGroundReach) + 4.0;
        grounds[size_t(k)] = region::make_ground(dir, { q.W.at.x, q.W.at.z }, { 0.0, 0.0 }, half, [&](double x, double z) {
            const glm::dvec3 g = q.W.point(x, z);
            const glm::dvec2 m = M.local(g);
            const float mx = float(m.x), mz = float(m.y);
            float dq, y;
            if (!q.f.near_edge(mx, mz, dq, y)) return 0.0f;
            // (each point's ground is one piece's: the nearest one's, the first of two as near)
            for (int o = 0; o < n; ++o) if (float e2, y2; o != k && P[size_t(o)]->f.near_edge(mx, mz, e2, y2) && (e2 < dq || (e2 == dq && o < k))) return 0.0f;
            return delta(m.x, m.y, dq);
        }, &bad[size_t(k)]);
    };
    for (int k = 0; k < n; k += 8) {
        std::vector<std::future<void>> all; for (int j = k; j < std::min(k + 8, n); ++j) all.push_back(std::async(std::launch::async, ground_of, j)); for (auto& q : all) q.get();
    }
    for (int k = 0; k < n; ++k) {
        if (grounds[size_t(k)].empty()) {      // (a piece that lies in a tunnel from end to end moves no ground: it has none, and an older one's goes)
            if (bad[size_t(k)] != region::kNoGround) return no(id + "-" + std::to_string(k + 1) + ": " + bad[size_t(k)]);
            std::error_code ec; fs::remove_all(fs::u8path(folder + "/" + id + "/" + std::to_string(k + 1) + "/ground"), ec);
        }
        for (const std::string& f : grounds[size_t(k)]) if (region::Tile t; sector_roads::read_tile(folder + "/" + id + "/" + std::to_string(k + 1) + "/" + f, t) && t.id.level() == region::kTileLevel) made[t.id.v].push_back(std::move(t));
    }
    const auto as_made = [&](double x, double z) {      // (the land with all of the road's ground in it)
        const glm::dvec3 g = M.point(x, z); double y = high(g);
        glm::dvec2 f; const auto it = made.find(sector::cell_at(g, region::kTileLevel, &f).v);
        if (it != made.end()) for (const region::Tile& t : it->second) y += double(region::sample_raw(t, float(f.x), float(f.y)));      // (several pieces' of one sector: added up)
        return y;
    };
    if (!tubes.empty()) {      // (is there earth over it everywhere)
        double least = 1e9, where = 0.0; int bare = 0; float u = 0.0f;
        for (size_t i = 1; i < L.p.size(); ++i) {
            const glm::dvec2 a(L.p[i - 1].x, L.p[i - 1].z), b(L.p[i].x, L.p[i].z), d = b - a; const double len = glm::length(d); u += glm::distance(L.p[i - 1], L.p[i]);
            const auto w = std::find_if(L.bores.begin(), L.bores.end(), [&](const sector_roads::Bore& t) { return u > t.a + 3.0f && u < t.b - 3.0f; });
            if (len < 1e-6 || w == L.bores.end()) continue;
            for (int k = -4; k <= 4; ++k) {
                const double f = double(k) / 4.0, out_by = f * double(L.half + sector_roads::kWallOut + 0.5f); const glm::dvec2 q = b + glm::dvec2(-d.y, d.x) / len * out_by;
                const double over_it = as_made(q.x, q.y) - double(L.p[i].y) - double(sector_roads::kWallTop) - double(sector_roads::kVault) * std::sqrt(1.0 - 0.96 * f * f);
                if (over_it < 0.4) { ++bare; break; }
                if (over_it < least) { least = over_it; where = double(u); }
            }
        }
        if (bare) out.said.push_back(std::to_string(bare) + " points of its tunnels have no earth over them");
        else { char t[120]; std::snprintf(t, sizeof(t), "over its tunnels lie at least %.1f m of earth (at %.0f m)", least, where); out.said.push_back(t); }
    }
    // ---- what stands round its portals: each portal's in the piece that has it
    std::vector<sector_scenery::Scene> scenes(static_cast<size_t>(n));
    {
        const sector_scenery::Site site{ as_made, [&](double x, double z) { float d, y; return whole.near_edge(float(x), float(z), d, y) ? d : 1e9f; } };
        std::vector<std::future<void>> all; size_t rocks = 0, plants = 0;
        for (int k = 0; k < n; ++k) all.push_back(std::async(std::launch::async, [&, k] {
            const Piece& q = *P[size_t(k)]; uint32_t i = 0;
            for (const sector_roads::Mouth& m : whole.mouths) {
                ++i;
                const bool here = std::any_of(L.p.begin() + ptrdiff_t(q.a), L.p.begin() + ptrdiff_t(q.b), [&](const glm::vec3& p) { return glm::distance(flat(p), flat(m.at)) < 6.0f; });
                if (here) sector_scenery::portal(site, m.at, -glm::dvec2(m.in), m.half, i, scenes[size_t(k)]);
            }
        }));
        for (auto& q : all) q.get();
        for (const auto& q : scenes) { rocks += q.rocks.size(); plants += q.plants.size(); }
        if (rocks) out.said.push_back(std::to_string(rocks) + " rocks and " + std::to_string(plants) + " bushes and trees round its portals");
    }
    for (int k = 0; k < n; ++k) {
        Piece& q = *P[size_t(k)];
        const std::string pid = id + "-" + std::to_string(k + 1), dir = folder + "/" + id + "/" + std::to_string(k + 1);
        std::error_code ec;
        const std::vector<std::string>& tiles = grounds[size_t(k)];
        const std::vector<Line> one{ q.l };
        const std::string col = sector_roads::col_text(one) + sector_scenery::lines(scenes[size_t(k)], [&](const glm::dvec3& p) { const glm::dvec2 e2 = q.W.local(M.point(p.x, p.z)); return glm::dvec3(e2.x, p.y - q.W.at.y, e2.y); }),
                          ways = sector_roads::ways_text(one, 0);
        char b[320];
        // (its outline: a spot on the road, with the road itself; nothing of the planet's own on either)
        std::snprintf(b, sizeof(b), "place %s\n  shape disc %.2f %.2f 3\n  at %.2f %.3f %.2f\n  clear rocks 8\n  clear props 6\n  clear trees 5\n", pid.c_str(), q.W.at.x, q.W.at.z, q.W.at.x, q.W.at.y, q.W.at.z);
        std::vector<Line> claimed; for (const Line& l : one) for (Line& o : sector_roads::open_parts(l, 5.0f)) claimed.push_back(std::move(o));      // (what grows on the mountain over a tunnel stays)
        const std::string pl = "# " + of + ", piece " + std::to_string(k + 1) + " of " + std::to_string(n) + ". Made by `vibe_sectors link`.\n" + b + sector_roads::claims(claimed, [&](double x, double z) { return q.W.point(x, z); });
        places::Registry R;
        if (!R.parse(pl, &err)) return no(pid + ": its .places is not understood: " + err);
        // (a new number when players have another road of that name already)
        int version = 1;
        for (const sr::Entry& o : reg.entries) if (o.id == pid) { const res::Blob was = res::read("file:" + dir + "/roads.ways"); version = o.version + (was.ok && was.text() == ways ? 0 : 1); }
        std::string pkg = "# " + of + ", piece " + std::to_string(k + 1) + " of " + std::to_string(n) + ". Made by `vibe_sectors link`.\nvibe-place 2\nid " + pid + "\nversion " + std::to_string(version) + "\nplaces road.places\n";
        for (const std::string& f : tiles) pkg += "heights " + f + "\n";
        glm::vec4 box(1e9f, 1e9f, -1e9f, -1e9f);      // (how near somebody is, is how near the road: not its middle)
        for (const glm::vec3& p : q.l.p) box = { std::min(box.x, p.x), std::min(box.y, p.z), std::max(box.z, p.x), std::max(box.w, p.z) };
        std::snprintf(b, sizeof(b), "box plot %.1f %.1f %.1f %.1f\n", double(box.x - q.l.half), double(box.y - q.l.half), double(box.z + q.l.half), double(box.w + q.l.half));
        pkg += b;
        pkg += std::string(sector_roads::kManifestLines) + "level near in 640 out 720 draw roads:s\nlevel far draw roads:l2\n" + (q.l.bores.empty() ? "" : sector_roads::kTunnelLines) + (q.l.bridges.empty() ? "" : sector_roads::kBridgeLines);
        place_package::Package t;
        if (!place_package::parse(pkg, t, &err)) return no(pid + ": its place.pkg is not understood: " + err);
        if (!sector_roads::write(dir + "/roads.col", col) || !sector_roads::write(dir + "/roads.ways", ways) || !sector_roads::write(dir + "/road.places", pl) || !sector_roads::write(dir + "/place.pkg", pkg)) return no("could not write into " + dir);
        if (fs::exists(fs::u8path(dir + "/roads.mesh"), ec)) fs::remove(fs::u8path(dir + "/roads.mesh"), ec);      // (its model used to be a file: the game makes it of roads.ways)
        out.bytes += col.size() + ways.size() + pl.size() + pkg.size();
        for (const std::string& f : tiles) out.bytes += size_t(fs::file_size(fs::u8path(dir + "/" + f), ec));
        lines += "road " + sector::name(sector::cell_at(q.W.G, settlements::kLevel)) + " " + pid + " " + std::to_string(version) + " " + id + "/" + std::to_string(k + 1) + "\n";
    }
    out.pieces = n;
    // (what an earlier, longer one of the same name left)
    for (int k = n + 1; ; ++k) { std::error_code ec; const fs::path old = fs::u8path(folder + "/" + id + "/" + std::to_string(k)); if (!fs::exists(old / "roads.ways", ec)) break; fs::remove_all(old, ec); }
    sector_roads::say_gap(sector_roads::gap_under(sector_roads::ground_parts(L, -1.5f), as_made), out.said);
    // ---- its lines in the register (what an earlier one of the same name left there goes)
    std::string o; bool in = false;
    for (const std::string& l : sector_roads::lines_of(text)) {
        if (l.rfind("# --- " + id + ": ", 0) == 0) { in = true; continue; }
        if (in) { if (l == end) in = false; continue; }
        o += l + "\n";
    }
    while (o.size() > 1 && o[o.size() - 1] == '\n' && o[o.size() - 2] == '\n') o.pop_back();
    o += "\n" + begin + "\n" + lines + end + "\n";
    if (!sr::parse(o, root, {}, reg, &err) || !sector_roads::write(root, o)) return no(root + " could not be written: " + err);
    return true;
}

}  // namespace vibe::sector_link
