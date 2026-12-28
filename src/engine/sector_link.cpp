// A road from one sector to another: sector_link.h.
#include "engine/sector_link.h"

#include "engine/place_package.h"
#include "engine/region_make.h"
#include "engine/sector_register.h"
#include "engine/sector_roads_land.h"
#include "engine/settlements.h"

#include <cmath>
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
// One of the two places: its ground, its roads as they lie.
struct Side {
    std::string name, folder; Land W; std::vector<Line> roads;
    int road = -1; bool last = false;
    glm::dvec3 end() const { const glm::vec3 p = last ? roads[size_t(road)].p.back() : roads[size_t(road)].p.front(); return { double(p.x), double(p.y), double(p.z) }; }
    double grounds() const {      // (how far from its middle its houses and yards reach)
        double r = 60.0;
        const places::Place& p = W.R.all()[0];
        const auto shape = [&](places::Shape k, const glm::vec4& a) {
            if (k == places::Shape::Rect) for (const float x : { a.x, a.z }) for (const float z : { a.y, a.w }) r = std::max(r, 25.0 + glm::distance(glm::dvec2(x, z), glm::dvec2(W.at.x, W.at.z)));
            else if (k == places::Shape::Disc) r = std::max(r, 25.0 + double(a.z) + glm::distance(glm::dvec2(a.x, a.y), glm::dvec2(W.at.x, W.at.z)));
        };
        shape(p.shape, p.a); for (const auto& q : p.more) shape(q.first, q.second);
        return std::min(r, 600.0);
    }
    glm::dvec2 out_of() const {      // (the way its road runs where it ends)
        const auto& p = roads[size_t(road)].p; const size_t n = p.size(), k = std::min<size_t>(2, n - 1);
        return glm::normalize(glm::dvec2(last ? flat(p[n - 1]) - flat(p[n - 1 - k]) : flat(p[0]) - flat(p[k])));
    }
};
bool read_side(const std::string& folder, float wl, Side& S, std::string& why) {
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
    const std::string ways = p.file_of("ways");
    const res::Blob w = ways.empty() ? res::Blob{} : res::read("file:" + folder + "/" + ways);
    if (!w.ok || !sector_roads::parse_ways(w.text(), S.roads, nullptr, &err) || S.roads.empty()) { why = p.id + " has no roads yet: give it a roads file and run `vibe_sectors roads " + folder + "`" + (err.empty() ? "" : " (" + err + ")"); return false; }
    S.folder = folder;
    return true;
}
std::vector<std::string> words(const std::string& s, char at) { std::vector<std::string> v(1); for (const char c : s) if (c == at) v.emplace_back(); else v.back() += c; return v; }
}  // namespace

bool make(const std::string& folder, const std::string& from, const std::string& to, std::string id, float wl, Made& out, std::string* error) {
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

    // ---- one flat map for both: metres east and south of the point halfway; heights over the sea
    Land M;
    const auto stand = [&](const Side& s) { const glm::dvec3 e = s.end(); return s.W.point(e.x, e.z); };
    { const glm::dvec2 h = globe::home_az(glm::normalize(stand(S[0]) + stand(S[1]))); M.stand({ h.x, 0.0, h.y }, wl); }
    const auto high = [&](const glm::dvec3& q) {
        const glm::dvec2 h = globe::home_az(q);
        double y = double(world_ground_at(q, wl, 9));
        for (const Side& s : S) if (globe::ground_distance(q, s.W.G) < 3000.0) y = double(s.W.R.ground(float(y), float(h.x), float(h.y)));
        for (const Side& s : S) if (globe::ground_distance(q, s.W.G) < 3000.0) y += s.W.own.at(q);
        return y;
    };
    const auto land = [&](double x, double z) { return high(M.point(x, z)); };
    std::vector<Line> theirs;                     // (both places' roads on this map)
    Field near_them;
    for (const Side& s : S) for (Line l : s.roads) {
        for (glm::vec3& p : l.p) { const glm::dvec2 q = M.local(s.W.point(p.x, p.z)); p = { float(q.x), float(s.W.at.y + double(p.y)), float(q.y) }; }
        near_them.add(l, sector_roads::kGroundReach);
        theirs.push_back(std::move(l));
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
        d[k] = u; e[k] = c + u * in;
    }
    // what it keeps clear of: the planet's own villages, other places of the register, and the two places themselves but where it joins them
    struct Disc { glm::dvec2 c; double r; };
    std::vector<Disc> discs;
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
    for (const sr::Entry& q : reg.entries) if (q.what == sr::Entry::Place && q.id != S[0].name && q.id != S[1].name) {
        Side o; std::string w;
        if (!q.hosted() && read_side(q.from, wl, o, w)) discs.push_back({ M.local(o.W.G), 400.0 }); else if (globe::ground_distance(sector::centre(q.sector), M.G) < around + 5000.0) discs.push_back({ M.local(sector::centre(q.sector)), 700.0 });
    }
    for (const Side& s : S) {
        discs.push_back({ M.local(s.W.G), s.grounds() });
    }
    ask.a = e[0]; ask.b = e[1]; ask.da = d[0]; ask.db = d[1]; ask.height = land; ask.water = double(wl) + 1.2;
    ask.shut = [&](double x, double z) {
        const glm::dvec2 p(x, z);
        if (glm::distance(p, e[0]) < 130.0 || glm::distance(p, e[1]) < 130.0) return false;
        for (const Disc& q : discs) if (glm::distance(p, q.c) < q.r) return true;
        float o, y; return near_them.near_edge(float(x), float(z), o, y) && o < 20.0f;
    };
    std::vector<glm::dvec2> way;
    if (!find_way(ask, way, &err)) return no(err);

    // ---- the road along it, at the two roads' heights where it meets them
    sector_roads::Road r;
    r.name = id; r.width = std::max({ kWidth, 2.0f * S[0].roads[size_t(S[0].road)].half, 2.0f * S[1].roads[size_t(S[1].road)].half }); r.middle = r.edges = true; r.cars = 1;      // (as steep as a road for cars may be)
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
    Line L = std::move(v[0]);
    L.cars = 0;
    for (int k = 0; k < 2; ++k) if (!S[k].roads[size_t(S[k].road)].turn) {      // (a road that just ends: from its last cut on, without a gap)
        const glm::dvec3 p = S[k].end(); const glm::vec3 q(float(e[k].x), float(S[k].W.at.y + p.y), float(e[k].y));
        if (k == 0) { while (L.p.size() > 4 && glm::dot(glm::dvec2(flat(L.p[0]) - flat(q)), d[0]) < 0.5) { L.p.erase(L.p.begin()); L.w.erase(L.w.begin()); } L.p.insert(L.p.begin(), q); L.w.insert(L.w.begin(), L.half); }
        else { while (L.p.size() > 4 && glm::dot(glm::dvec2(flat(L.p.back()) - flat(q)), d[1]) < 0.5) { L.p.pop_back(); L.w.pop_back(); } L.p.push_back(q); L.w.push_back(L.half); }
    }
    std::vector<double> s(L.p.size(), 0.0);
    for (size_t i = 1; i < s.size(); ++i) s[i] = s[i - 1] + double(glm::distance(L.p[i], L.p[i - 1]));
    out.metres = s.back();
    for (int k = 0; k < 2; ++k) if (const Line& o = S[k].roads[size_t(S[k].road)]; !o.turn)      // (as wide as the road it goes on from, where it does)
        for (size_t i = 0; i < s.size(); ++i) L.w[i] = glm::mix(o.half, L.w[i], smooth(float((k ? s.back() - s[i] : s[i]) / 40.0)));

    for (int k = 0; k < 2; ++k) if (S[k].roads[size_t(S[k].road)].turn) L.calm.push_back(L.s0 + float(k ? s.back() - 8.0 : 8.0));      // (as it was laid while it lies on the other's turning circle: the two are one surface there)

    // ---- its pieces
    const int n = std::max(1, int(std::lround(s.back() / kPiece)));
    struct Piece { size_t a = 0, b = 0; Field f; Land W; Line l; };
    std::vector<std::unique_ptr<Piece>> P;
    for (int k = 0; k < n; ++k) {
        auto q = std::make_unique<Piece>();
        q->a = k ? P.back()->b : 0;
        q->b = k + 1 == n ? s.size() - 1 : size_t(std::lower_bound(s.begin(), s.end(), s.back() * double(k + 1) / double(n)) - s.begin());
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
        q->l.s0 = L.s0 + float(s[q->a]);      // (its paint, its patches and its settling go on where the piece before it stopped)
        P.push_back(std::move(q));
    }
    const std::string of = id + ": the road from " + S[0].name + " to " + S[1].name;
    const std::string begin = "# --- " + of + " (made by `vibe_sectors link`: change it by making it again)", end = "# --- to here (" + id + ")";
    std::string lines;
    sector_roads::Tiles made;
    for (int k = 0; k < n; ++k) {
        Piece& q = *P[size_t(k)];
        const std::string pid = id + "-" + std::to_string(k + 1), dir = folder + "/" + id + "/" + std::to_string(k + 1);
        std::error_code ec; fs::create_directories(fs::u8path(dir), ec);
        double half = 0.0;
        for (const glm::vec3& p : q.l.p) half = std::max({ half, std::abs(double(p.x)), std::abs(double(p.z)) });
        half += double(q.l.half) + double(sector_roads::kGroundReach) + 4.0;
        const std::vector<std::string> tiles = region::make_ground(dir, { q.W.at.x, q.W.at.z }, { 0.0, 0.0 }, half, [&](double x, double z) {
            const glm::dvec3 g = q.W.point(x, z);
            const glm::dvec2 m = M.local(g);
            const float mx = float(m.x), mz = float(m.y);
            float dq, y;
            if (!q.f.near_edge(mx, mz, dq, y)) return 0.0f;
            // (each point's ground is one piece's: the nearest one's, the first of two as near)
            for (int o = 0; o < n; ++o) if (float e2, y2; o != k && P[size_t(o)]->f.near_edge(mx, mz, e2, y2) && (e2 < dq || (e2 == dq && o < k))) return 0.0f;
            float w = 1.0f;
            if (float e2, y2; near_them.near_edge(mx, mz, e2, y2)) w = smooth((e2 - dq) / 4.0f + 0.5f);      // (the ground at the places' own roads is theirs)
            return w <= 0.0f ? 0.0f : w * sector_roads::ground_delta(q.f, mx, mz, float(sector_roads::crest(q.f, land, m.x, m.y)));
        }, &err);
        if (tiles.empty()) return no(pid + ": " + err);
        for (const std::string& f : tiles) { region::Tile t; if (sector_roads::read_tile(dir + "/" + f, t) && t.id.level() == region::kTileLevel) made.t.push_back(std::move(t)); }
        const std::vector<Line> one{ q.l };
        const std::string mesh = sector_roads::mesh_text(one), col = sector_roads::col_text(one), ways = sector_roads::ways_text(one, 0);
        char b[320];
        // (its outline: a spot on the road, with the road itself; nothing of the planet's own on either)
        std::snprintf(b, sizeof(b), "place %s\n  shape disc %.2f %.2f 3\n  at %.2f %.3f %.2f\n  clear rocks 8\n  clear props 6\n  clear trees 5\n", pid.c_str(), q.W.at.x, q.W.at.z, q.W.at.x, q.W.at.y, q.W.at.z);
        const std::string pl = "# " + of + ", piece " + std::to_string(k + 1) + " of " + std::to_string(n) + ". Made by `vibe_sectors link`.\n" + b + sector_roads::claims(one, [&](double x, double z) { return q.W.point(x, z); });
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
        pkg += std::string(sector_roads::kManifestLines) + "level near in 640 out 720 draw roads:s\nlevel far draw roads:l2\n";
        place_package::Package t;
        if (!place_package::parse(pkg, t, &err)) return no(pid + ": its place.pkg is not understood: " + err);
        if (!sector_roads::write(dir + "/roads.mesh", mesh) || !sector_roads::write(dir + "/roads.col", col) || !sector_roads::write(dir + "/roads.ways", ways) || !sector_roads::write(dir + "/road.places", pl) || !sector_roads::write(dir + "/place.pkg", pkg)) return no("could not write into " + dir);
        out.bytes += mesh.size() + col.size() + ways.size() + pl.size() + pkg.size();
        for (const std::string& f : tiles) out.bytes += size_t(fs::file_size(fs::u8path(dir + "/" + f), ec));
        lines += "road " + sector::name(sector::cell_at(q.W.G, settlements::kLevel)) + " " + pid + " " + std::to_string(version) + " " + id + "/" + std::to_string(k + 1) + "\n";
    }
    out.pieces = n;
    sector_roads::say_gap(sector_roads::gap_under({ L }, [&](double x, double z) {
        const glm::dvec3 g = M.point(x, z); double y = high(g);
        for (const region::Tile& t : made.t) if (glm::dvec2 f; sector::cell_at(g, region::kTileLevel, &f) == t.id) y += double(region::sample_raw(t, float(f.x), float(f.y)));      // (several pieces' of one sector: added up)
        return y;
    }), out.said);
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
