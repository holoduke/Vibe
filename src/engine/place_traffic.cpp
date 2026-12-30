#include "engine/place_traffic.h"

#include "engine/commute_lanes.h"
#include "engine/highway.h"
#include "engine/log.h"
#include "engine/north_commute.h"
#include "engine/package_levels.h"
#include "engine/place_package.h"
#include "engine/resource.h"
#include "engine/world_places.h"

#include <algorithm>
#include <cmath>
#include <map>
#include <mutex>
#include <sstream>

namespace vibe::place_traffic {
namespace {
glm::vec2 flat(glm::vec3 p) { return { p.x, p.z }; }
bool number(const std::string& w, float& v) { char* e = nullptr; v = std::strtof(w.c_str(), &e); return e != w.c_str() && *e == 0 && std::isfinite(v); }
bool inside(glm::vec4 b, glm::vec2 p) { return p.x >= std::min(b.x, b.z) && p.x <= std::max(b.x, b.z) && p.y >= std::min(b.y, b.w) && p.y <= std::max(b.y, b.w); }
// Where the line a + s d meets the line p + t e; `a` itself when they run the same way.
glm::vec2 meet(glm::vec2 a, glm::vec2 d, glm::vec2 p, glm::vec2 e) {
    const float den = d.x * e.y - d.y * e.x;
    if (std::abs(den) < 0.05f) return a;
    return a + d * (((p.x - a.x) * e.y - (p.y - a.y) * e.x) / den);
}
}  // namespace

bool Traffic::cleared(glm::vec2 p) const { return std::any_of(clear.begin(), clear.end(), [&](glm::vec4 b) { return inside(b, p); }); }

bool parse(std::string_view text, Traffic& out, std::string* error) {
    out = Traffic{};
    std::istringstream in{ std::string(text) };
    std::string ln;
    int n = 0;
    bool head = false;
    const auto no = [&](const std::string& w) { if (error) *error = "line " + std::to_string(n) + ": " + w; return false; };
    while (std::getline(in, ln)) {
        ++n;
        if (const size_t h = ln.find('#'); h != std::string::npos) ln.resize(h);
        std::istringstream ls(ln);
        std::vector<std::string> w;
        for (std::string s; ls >> s;) w.push_back(s);
        if (w.empty()) continue;
        const std::string kw = w[0];
        std::vector<float> f(w.size(), 0.0f);
        std::vector<char> num(w.size(), 0);
        for (size_t i = 1; i < w.size(); ++i) num[i] = number(w[i], f[i]);
        const auto numbers = [&](size_t from, size_t count) { if (w.size() < from + count) return false; for (size_t i = from; i < from + count; ++i) if (!num[i]) return false; return true; };
        const size_t colon = size_t(std::find(w.begin(), w.end(), ":") - w.begin());
        if (!head) {
            if (kw != "vibe-traffic" || w.size() != 2 || w[1] != "1") return no("the first statement must be `vibe-traffic 1`");
            head = true;
        } else if (kw == "name") {
            for (size_t i = 1; i < w.size(); ++i) out.site.name += (i > 1 ? " " : "") + w[i];
        } else if (kw == "for") {
            for (size_t i = 1; i < w.size(); ++i) {
                const auto* k = std::find_if(std::begin(npc::outings::kWords), std::end(npc::outings::kWords), [&](const auto& q) { return w[i] == q.word; });
                if (k == std::end(npc::outings::kWords)) return no("nobody comes for `" + w[i] + "`");
                out.site.what |= k->bit;
            }
        } else if (kw == "open" || kw == "stay") {
            if (w.size() != 3 || !numbers(1, 2) || f[1] < 0.0f || f[2] <= f[1]) return no(kw + " <from> <to>");
            if (kw == "open") { out.site.from = f[1]; out.site.to = f[2]; } else { out.site.stay0 = f[1]; out.site.stay1 = f[2]; }
        } else if (kw == "weight") {
            if (w.size() != 2 || !num[1] || f[1] <= 0.0f) return no("weight <w>");
            out.site.weight = f[1];
        } else if (kw == "staff") {
            if (w.size() < 2 || !num[1] || f[1] < 0.0f || f[1] > 60.0f) return no("staff <n> ..");
            out.site.staff = int(f[1]);
            static const char* kDress[] = { "civilian", "office", "technician", "medic", "worker" };
            for (size_t i = 2; i < w.size(); ++i) {
                if (w[i] == "nights") { out.site.nights = true; continue; }
                if (w[i] == "later" && i + 1 < w.size() && num[i + 1]) { out.site.later = f[++i]; continue; }
                const auto* d = std::find(std::begin(kDress), std::end(kDress), w[i]);
                if (d == std::end(kDress)) return no("staff: what is `" + w[i] + "`?");
                out.site.dress = uint8_t(d - std::begin(kDress));
            }
        } else if (kw == "road" || kw == "line") {
            const size_t o = kw == "road" ? 2 : 1;
            if (!numbers(o, 1)) return no(kw + ": how far is a lane from the middle?");
            if (kw == "road") out.road = w[1];
            out.offset = f[o];
            for (size_t i = o + 1; i < std::min(colon, w.size()); ++i) if (w[i] == "speed" && i + 1 < w.size() && num[i + 1]) out.road_speed = f[++i]; else return no(kw + ": what is `" + w[i] + "`?");
            if (kw == "line") {
                if (colon + 1 >= w.size() || (w.size() - colon - 1) % 3 || !numbers(colon + 1, w.size() - colon - 1)) return no("line <offset> : x y z  x y z ..");
                for (size_t i = colon + 1; i < w.size(); i += 3) out.line.push_back({ f[i], f[i + 1], f[i + 2] });
            }
        } else if (kw == "from") {
            if (w.size() < 2) return no("from <road>");
            out.parent = w[1];
            if (numbers(2, 1)) out.parent_offset = f[2];
        } else if (kw == "level") {
            if (!numbers(1, 1)) return no("level <y>");
            out.level = f[1];
        } else if (kw == "way") {
            if (!numbers(2, 1) || f[2] <= 0.0f || colon >= w.size()) return no("way <name> <m/s> [gives] [back <way>] : <points>");
            Way y; y.name = w[1]; y.speed = f[2];
            for (size_t i = 3; i < colon; ++i) if (w[i] == "gives") { y.gives = true; if (i + 1 < colon && num[i + 1]) y.rank = int(f[++i]); } else if (w[i] == "back" && i + 1 < colon) y.back = w[++i]; else return no("way " + y.name + ": what is `" + w[i] + "`?");
            if (!y.back.empty() && std::none_of(out.ways.begin(), out.ways.end(), [&](const Way& o) { return o.name == y.back; })) return no("way " + y.name + ": there is no way " + y.back + " before it");
            float r = 5.0f;
            for (size_t i = colon + 1; i < w.size(); ++i) {
                if (w[i] == "in" && i == colon + 1) y.in = true;
                else if (w[i] == "out" && i + 1 == w.size()) y.out = true;
                else if (float v; w[i][0] == 'r' && number(w[i].substr(1), v)) r = std::max(v, 0.5f);
                else if (numbers(i, 2)) { y.pts.push_back({ f[i], f[i + 1], r }); ++i; }
                else return no("way " + y.name + ": what is `" + w[i] + "`?");
            }
            if (y.pts.size() + size_t(y.in) + size_t(y.out) < 2 || y.pts.empty()) return no("way " + y.name + ": two points at least");
            out.ways.push_back(std::move(y));
        } else if (kw == "walk" || kw == "stand") {
            std::vector<glm::vec3> v;
            float y = out.level;
            for (size_t i = colon + 1; i < w.size(); ++i)
                if (float h; w[i][0] == 'y' && number(w[i].substr(1), h)) y = h;
                else if (numbers(i, 2)) { v.push_back({ f[i], y, f[i + 1] }); ++i; }
                else return no(kw + ": what is `" + w[i] + "`?");
            if (colon != 1 || v.empty() || (kw == "walk" && v.size() < 2)) return no(kw + " : x z  x z ..");
            if (kw == "walk") out.walks.push_back(std::move(v)); else { out.stands = std::move(v); out.site.outside = true; }
        } else if (kw == "take" || kw == "clear") {
            if (w.size() != 5 || !numbers(1, 4)) return no(kw + " <x0> <z0> <x1> <z1>");
            (kw == "take" ? out.take : out.clear).push_back({ f[1], f[2], f[3], f[4] });
        } else if (kw == "others") {
            if (w.size() != 3 || !numbers(1, 2) || f[2] < 1.0f) return no("others <first> <step>");
            out.strangers.push_back({ int(f[1]), int(f[2]) });
        } else return no("what is `" + kw + "`?");
    }
    if (!head) return no("it is empty");
    if (out.site.name.empty()) return no("it has no name");
    if (out.road.empty() == out.line.empty()) return no("one road, or one line");
    if (out.ways.empty() || !out.ways.front().in) return no("the first way must begin with `in`");
    if (std::none_of(out.ways.begin(), out.ways.end(), [](const Way& y) { return y.out; })) return no("no way goes `out`");
    if (out.walks.empty() || out.take.empty()) return no("it needs a walk and the bays to take");
    if (!out.stands.empty() && out.walks.size() != 1) return no("one walk to where they stand");
    return true;
}

Line rounded(const std::vector<glm::vec3>& pts, float y) {
    Line out;
    const auto put = [&](glm::vec2 q) {
        if (!out.empty()) {
            const glm::vec2 a = flat(out.back());
            const float d = glm::distance(a, q);
            if (d < 0.05f) return;
            for (int k = 1, n = int(d / 3.0f); k <= n; ++k) if (d * float(k) / float(n + 1) > 0.05f) { const glm::vec2 m = glm::mix(a, q, float(k) / float(n + 1)); out.push_back({ m.x, y, m.y }); }
        }
        out.push_back({ q.x, y, q.y });
    };
    for (size_t i = 0; i < pts.size(); ++i) {
        const glm::vec2 v(pts[i].x, pts[i].y);
        if (i == 0 || i + 1 == pts.size()) { put(v); continue; }
        const glm::vec2 a(pts[i - 1].x, pts[i - 1].y), b(pts[i + 1].x, pts[i + 1].y);
        const float la = glm::distance(a, v), lb = glm::distance(v, b);
        if (la < 0.05f || lb < 0.05f) continue;
        const glm::vec2 ta = (v - a) / la, tb = (b - v) / lb;
        // (a circle that touches both legs: its legs' length from the corner is r tan(half the turn))
        const float turn = std::acos(std::clamp(glm::dot(ta, tb), -1.0f, 1.0f));
        if (turn < 0.03f) { put(v); continue; }
        const float leg = std::min({ pts[i].z * std::tan(std::min(turn, 2.8f) * 0.5f), la * (i == 1 ? 0.95f : 0.5f), lb * (i + 2 == pts.size() ? 0.95f : 0.5f) });
        const float r = leg / std::tan(std::min(turn, 2.8f) * 0.5f), side = ta.x * tb.y - ta.y * tb.x > 0.0f ? 1.0f : -1.0f;
        const glm::vec2 p0 = v - ta * leg, c = p0 + glm::vec2(-ta.y, ta.x) * side * r;
        put(p0);
        const int n = std::max(3, int(turn * r / 1.2f));
        for (int k = 1; k <= n; ++k) {
            const float g = side * turn * float(k) / float(n);
            const glm::vec2 q = p0 - c;
            put(c + glm::vec2(q.x * std::cos(g) - q.y * std::sin(g), q.x * std::sin(g) + q.y * std::cos(g)));
        }
    }
    return out;
}

Line way_line(const Way& w, glm::vec3 base, float level, const Line& in, const Line& out) {
    std::vector<glm::vec3> p;
    for (const glm::vec3& q : w.pts) p.push_back({ base.x + q.x, base.z + q.y, q.z });
    const auto on = [&](glm::vec3& corner, glm::vec2 other, bool has_other, glm::vec2 a, glm::vec2 t) {
        // (the corner next to the road's lane lies on that lane's line: moved along the way's own leg on to it)
        const glm::vec2 v(corner.x, corner.y);
        const glm::vec2 m = has_other && glm::distance(other, v) > 0.1f ? meet(v, glm::normalize(other - v), a, t) : a + t * glm::dot(v - a, t);
        if (glm::distance(m, v) < 6.0f) { corner.x = m.x; corner.y = m.y; }
    };
    float y0 = base.y + level, y1 = y0;
    if (w.in && in.size() > 1) {
        const glm::vec2 a = flat(in.back()), t = glm::normalize(a - flat(in[in.size() - 2]));
        on(p.front(), p.size() > 1 ? glm::vec2(p[1].x, p[1].y) : glm::vec2(0.0f), p.size() > 1, a, t);
        const glm::vec2 s = a - t * 3.0f;
        p.insert(p.begin(), { s.x, s.y, 5.0f });
        y0 = in.back().y;
    }
    if (w.out && out.size() > 1) {
        const glm::vec2 a = flat(out.front()), t = glm::normalize(flat(out[1]) - a);
        on(p.back(), p.size() > 1 ? glm::vec2(p[p.size() - 2].x, p[p.size() - 2].y) : glm::vec2(0.0f), p.size() > 1, a, t);
        const glm::vec2 s = a + t * 3.0f;
        p.push_back({ s.x, s.y, 5.0f });
        y1 = out.front().y;
    }
    Line L = rounded(p, base.y + level);
    // (the road's end and the place's paving: 6 m from the one height to the other)
    const float all = cm_len(L);
    float u = 0.0f;
    for (size_t i = 0; i < L.size(); ++i) {
        if (i) u += glm::distance(flat(L[i]), flat(L[i - 1]));
        if (w.in) L[i].y = glm::mix(y0, L[i].y, std::clamp((u - 3.0f) / 6.0f, 0.0f, 1.0f));
        if (w.out) L[i].y = glm::mix(y1, L[i].y, std::clamp((all - u - 3.0f) / 6.0f, 0.0f, 1.0f));
    }
    return L;
}

int append(npc::CommuteSetup& S, const Traffic& T, const std::string& id, glm::vec3 base, const std::vector<Bay>& bays, const Line& road, const Line& near_a, const Line& near_b) {
    if (road.size() < 4) return 0;
    const int work = int(S.sites.size()), walk0 = int(S.walks.size());
    Line in = cm_lane(road, T.offset, false, 0.03f), out = cm_lane(road, T.offset, true, 0.03f);
    north_commute::junction(S, id, near_a, near_b, in, out);
    std::vector<std::pair<int, Line>> ways;      // (those a bay is reached from)
    std::vector<int> back_of(S.lanes.size() + T.ways.size(), -1);
    const int way0 = int(S.lanes.size());
    for (const Way& w : T.ways) {
        Line L = way_line(w, base, T.level, in, out);
        if (w.back.empty()) ways.push_back({ int(S.lanes.size()), L });
        else for (size_t i = 0; i < T.ways.size(); ++i) if (T.ways[i].name == w.back) back_of[size_t(way0) + i] = int(S.lanes.size());
        S.lanes.push_back({ id + "-" + w.name, std::move(L), w.speed, w.gives, true, w.rank });
    }
    S.lanes.push_back({ id + "-in", std::move(in), T.road_speed, false, false });
    S.lanes.push_back({ id + "-out", std::move(out), T.road_speed, false, false });
    const auto fine = [&](const std::vector<glm::vec3>& v) {      // (points 2 m apart: a driver joins the nearest)
        std::vector<glm::vec3> p;
        for (size_t i = 0; i < v.size(); ++i) {
            if (i) for (float d = glm::distance(v[i], v[i - 1]), s = 2.0f; s < d - 0.5f; s += 2.0f) p.push_back(base + glm::mix(v[i - 1], v[i], s / d));
            p.push_back(base + v[i]);
        }
        return p;
    };
    for (const auto& w : T.walks) S.walks.push_back(fine(w));
    int got = 0;
    std::vector<glm::vec4> cars;
    for (size_t b = 0; b < bays.size(); ++b) {
        const glm::vec3 p = base + bays[b].p + glm::vec3(0.0f, 0.02f, 0.0f);
        const bool other = T.others(int(b));
        if (bays[b].car || other) { cars.push_back(glm::vec4(p, bays[b].yaw)); continue; }
        const glm::vec2 at(bays[b].p.x, bays[b].p.z);
        if (std::none_of(T.take.begin(), T.take.end(), [&](glm::vec4 q) { return inside(q, at); })) continue;
        // its aisle: the nearest way square to it, behind it or before it (a car goes in nose first, whichever way the file's own cars look)
        const glm::vec2 f(std::sin(bays[b].yaw), -std::cos(bays[b].yaw));
        int aisle = -1; float best = 1e9f; bool turned = false;
        for (const auto& [lane, L] : ways)
            for (size_t i = 1; i < L.size(); ++i) {
                const glm::vec2 a = flat(L[i - 1]), d = flat(L[i]) - a;
                const float len = glm::length(d);
                if (len < 0.05f || std::abs(glm::dot(d / len, f)) > 0.2f) continue;
                const glm::vec2 q = a + d * std::clamp(glm::dot(flat(p) - a, d) / (len * len), 0.0f, 1.0f) - flat(p);
                const float back = -glm::dot(q, f), aside = std::abs(q.x * f.y - q.y * f.x);
                if (std::abs(back) > 3.5f && std::abs(back) < 9.5f && aside < 1.0f && std::abs(back) < best) { best = std::abs(back); aisle = lane; turned = back < 0.0f; }
            }
        if (aisle < 0) continue;
        // the walk it is nearest to; one that is not beside the bay itself is reached along the aisle
        int walk = -1; float wd = 1e9f;
        for (size_t w = size_t(walk0); w < size_t(walk0) + T.walks.size(); ++w) for (const glm::vec3& q : S.walks[w]) if (const float d = glm::distance(flat(q), flat(p)); d < wd) { wd = d; walk = int(w); }
        if (!T.stands.empty()) {                 // (a place of his own to stand at the end of the walk)
            std::vector<glm::vec3> own = T.walks.front();
            own.push_back(T.stands[size_t(got) % T.stands.size()]);
            walk = int(S.walks.size());
            S.walks.push_back(fine(own));
        }
        npc::CommuteSetup::Bay B;
        B.p = p; B.yaw = bays[b].yaw + (turned ? 3.14159265f : 0.0f); B.aisle = aisle; B.aisle_out = back_of[size_t(aisle)]; B.walk = walk; B.work = work; B.via_aisle = wd > 6.0f;
        S.bays.push_back(B);
        ++got;
    }
    for (const glm::vec4& c : cars)      // (the parked cars beside the visitors' bays: a turn keeps clear of them)
        if (std::any_of(S.bays.end() - got, S.bays.end(), [&](const auto& B) { return glm::distance(flat(B.p), glm::vec2(c.x, c.z)) < 12.0f; })) S.standing.push_back(c);
    S.sites.push_back(T.site);
    return got;
}

const Traffic* of(std::string_view id) {
    static std::mutex m;
    static std::map<std::string, std::unique_ptr<Traffic>, std::less<>> known;
    std::lock_guard<std::mutex> lk(m);
    if (const auto it = known.find(id); it != known.end()) return it->second.get();
    std::unique_ptr<Traffic>& slot = known[std::string(id)];
    const place_package::Record* r = place_package::record(id);
    if (!r || r->traffic_file.empty()) return nullptr;
    const res::Blob b = res::read("file:" + r->root + "/" + r->traffic_file);
    auto t = std::make_unique<Traffic>();
    std::string why = b.error;
    if (!b.ok || !parse(b.text(), *t, &why)) { log::warnf("[traffic] %s/%s: %s - nobody drives there", r->id.c_str(), r->traffic_file.c_str(), why.c_str()); return nullptr; }
    slot = std::move(t);
    return slot.get();
}

bool kept_clear(std::string_view id, glm::vec3 p) { const Traffic* t = of(id); return t && t->cleared({ p.x, p.z }); }

void append_all(npc::CommuteSetup& S) {
    if (std::getenv("VIBE_NO_PLACE_TRAFFIC")) return;      // VIBE_NO_PLACE_TRAFFIC=1: nobody drives to the packages with a traffic file
    std::vector<std::string> ids;
    for (const auto& r : place_package::records()) if (!r.traffic_file.empty() && !place_package::hook_names(std::getenv("VIBE_NO_PLACE"), r.id)) ids.push_back(r.id);
    std::sort(ids.begin(), ids.end());
    for (const std::string& id : ids) {
        const Traffic* T = of(id);
        const place_package::Package* pk = T ? place_package::open(id) : nullptr;
        const glm::vec3 base = places::home().origin(id, glm::vec3(0.0f));
        if (!pk || base == glm::vec3(0.0f)) continue;
        // its bays, numbered as the package's loader numbers them (package_stream.cpp), and which of them have a car of its own
        std::vector<Bay> bays;
        for (const std::string& col : pk->cols) {
            const res::Blob b = res::read(pk->uri(col));
            if (!b.ok) continue;
            std::istringstream in{ std::string(b.text()) };
            for (std::string ln; std::getline(in, ln);) {
                glm::vec3 p; float yaw = 0.0f, toward = 0.0f;
                if (std::sscanf(ln.c_str(), "bay %f %f %f %f %f", &p.x, &p.y, &p.z, &yaw, &toward) != 5) continue;
                const bool car = pk->parked.on && pkg_levels::bay_taken(int(bays.size()) + pk->parked.seed, toward, pk->parked.take_far, pk->parked.take_near) && !T->cleared({ p.x, p.z });
                bays.push_back({ p, yaw, car });
            }
        }
        // its road, from the public road's side; the two lanes it leaves
        Line road;
        if (!T->line.empty()) for (const glm::vec3& p : T->line) road.push_back(base + p);
        else if (const auto* r = highway::road_points(T->road)) road = *r;
        if (road.size() < 2) { log::warnf("[traffic] %s: there is no road `%s` - nobody drives there", id.c_str(), T->road.c_str()); continue; }
        const Line* parent = nullptr;
        if (T->parent == "south") { float len = 0, lo = 0, hi = 0, steep = 0; int li = -1; if (highway::south_highway(len, lo, hi, steep, li)) parent = &highway::line_points(li); }
        else parent = highway::road_points(T->parent);
        if (!parent || parent->size() < 4) { log::warnf("[traffic] %s: there is no road `%s` it could leave - nobody drives there", id.c_str(), T->parent.c_str()); continue; }
        const auto away = [&](glm::vec3 p) { float d = 1e9f; for (const glm::vec3& q : *parent) d = std::min(d, glm::distance(flat(p), flat(q))); return d; };
        if (away(road.back()) < away(road.front())) std::reverse(road.begin(), road.end());
        if (road.size() < 6) {      // (a line of a few points: every 4 m one)
            Line fine;
            for (size_t i = 1; i < road.size(); ++i) for (int k = 0, n = std::max(1, int(glm::distance(road[i], road[i - 1]) / 4.0f)); k < n; ++k) fine.push_back(glm::mix(road[i - 1], road[i], float(k) / float(n)));
            fine.push_back(road.back());
            road = std::move(fine);
        }
        const float fall = highway::cross_fall(T->parent_offset);
        const int got = append(S, *T, id, base, bays, road, cm_lane(*parent, T->parent_offset, false, fall), cm_lane(*parent, T->parent_offset, true, fall));
        log::infof("[traffic] %s: %d of its %zu bays are for visitors, %d work there, %zu ways", T->site.name.c_str(), got, bays.size(), T->site.staff, T->ways.size());
    }
}

}  // namespace vibe::place_traffic
