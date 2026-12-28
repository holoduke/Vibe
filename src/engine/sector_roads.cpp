// A hosted place's own roads: sector_roads.h.
#include "engine/sector_roads.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <sstream>

namespace vibe::sector_roads {
namespace {

float smooth(float t) { t = std::clamp(t, 0.0f, 1.0f); return t * t * (3.0f - 2.0f * t); }
glm::vec2 flat(glm::vec3 p) { return { p.x, p.z }; }

// The curve through the points, a point every 0.5 m or so.
std::vector<glm::vec2> curve(const std::vector<glm::vec2>& q, bool loop) {
    std::vector<glm::vec2> v;
    const int n = int(q.size()), spans = loop ? n : n - 1;
    const auto at = [&](int i) { return loop ? q[size_t(((i % n) + n) % n)] : i < 0 ? 2.0f * q[0] - q[1] : i >= n ? 2.0f * q[size_t(n) - 1] - q[size_t(n) - 2] : q[size_t(i)]; };
    for (int i = 0; i < spans; ++i) {
        // (centripetal: no loops and no overshoot where the points lie unevenly)
        const glm::vec2 p0 = at(i - 1), p1 = at(i), p2 = at(i + 1), p3 = at(i + 2);
        const float d1 = std::sqrt(std::max(glm::distance(p0, p1), 1e-3f)), d2 = std::sqrt(std::max(glm::distance(p1, p2), 1e-3f)), d3 = std::sqrt(std::max(glm::distance(p2, p3), 1e-3f));
        const glm::vec2 m1 = d2 * ((p1 - p0) / d1 - (p2 - p0) / (d1 + d2) + (p2 - p1) / d2), m2 = d2 * ((p2 - p1) / d2 - (p3 - p1) / (d2 + d3) + (p3 - p2) / d3);
        const int k = std::max(2, int(glm::distance(p1, p2) / 0.5f));
        for (int j = 0; j < k; ++j) {
            const float t = float(j) / float(k), t2 = t * t, t3 = t2 * t;
            v.push_back((2 * t3 - 3 * t2 + 1) * p1 + (t3 - 2 * t2 + t) * m1 + (3 * t2 - 2 * t3) * p2 + (t3 - t2) * m2);
        }
    }
    v.push_back(loop ? q[0] : q.back());
    return v;
}

// Points along a line at the given metres.
struct Along {
    std::vector<glm::vec2> p; std::vector<float> s;
    explicit Along(std::vector<glm::vec2> v) : p(std::move(v)), s(p.size(), 0.0f) { for (size_t i = 1; i < p.size(); ++i) s[i] = s[i - 1] + glm::distance(p[i], p[i - 1]); }
    glm::vec2 at(float u) const {
        const size_t i = size_t(std::clamp<ptrdiff_t>(std::upper_bound(s.begin(), s.end(), u) - s.begin() - 1, 0, ptrdiff_t(p.size()) - 2));
        const float d = s[i + 1] - s[i];
        return glm::mix(p[i], p[i + 1], d > 1e-6f ? (u - s[i]) / d : 0.0f);      // (beyond its ends: straight on)
    }
};

// Half the road's width `u` metres past the turning place's middle (negative: before it).
float turn_half(float u, float half) {
    if (u > 0.0f) return std::sqrt(std::max(kTurnOut * kTurnOut - u * u, 0.0f));
    return std::max(half, kTurnR * smooth((u + kTurnIn) / kTurnIn) + kTurnOut - kTurnR);
}

// No steeper than `g`: halfway between the highest line under it and the lowest one over it (both of that slope).
void hold_grade(std::vector<float>& y, const std::vector<float>& s, float g, bool loop) {
    const size_t n = y.size();
    std::vector<float> lo = y, hi = y;
    for (int pass = 0; pass < (loop ? 2 : 1); ++pass) {
        for (size_t i = 1; i < n; ++i) { const float d = g * (s[i] - s[i - 1]); lo[i] = std::min(lo[i], lo[i - 1] + d); hi[i] = std::max(hi[i], hi[i - 1] - d); }
        for (size_t i = n - 1; i-- > 0;) { const float d = g * (s[i + 1] - s[i]); lo[i] = std::min(lo[i], lo[i + 1] + d); hi[i] = std::max(hi[i], hi[i + 1] - d); }
        if (loop) { lo[0] = lo[n - 1] = std::min(lo[0], lo[n - 1]); hi[0] = hi[n - 1] = std::max(hi[0], hi[n - 1]); }
    }
    for (size_t i = 0; i < n; ++i) y[i] = 0.5f * (lo[i] + hi[i]);
}

// The way across at each point (to the right of its way).
std::vector<glm::vec2> across(const Line& l) {
    const size_t n = l.p.size();
    std::vector<glm::vec2> v(n);
    for (size_t i = 0; i < n; ++i) {
        const glm::vec2 a = flat(l.p[i ? i - 1 : l.loop ? n - 2 : 0]), b = flat(l.p[i + 1 < n ? i + 1 : l.loop ? 1 : i]);
        const glm::vec2 d = b - a; const float k = glm::length(d);
        v[i] = k > 1e-5f ? glm::vec2(-d.y, d.x) / k : i ? v[i - 1] : glm::vec2(1.0f, 0.0f);
    }
    return v;
}

struct Text {
    struct G { std::string name, text; int n = 0; };
    std::vector<G> g;
    void tri(const char* name, glm::vec3 a, glm::vec3 b, glm::vec3 c, glm::vec2 ua, glm::vec2 ub, glm::vec2 uc) {
        glm::vec3 m = glm::cross(b - a, c - a); const float l = glm::length(m);
        if (l < 1e-6f) return;
        m /= l;
        if (m.y < 0.0f) { std::swap(b, c); std::swap(ub, uc); m = -m; }
        auto it = std::find_if(g.begin(), g.end(), [&](const G& q) { return q.name == name; });
        if (it == g.end()) { g.push_back({ name, {}, 0 }); it = g.end() - 1; }
        char t[200];
        const auto one = [&](glm::vec3 p, glm::vec2 u) { std::snprintf(t, sizeof(t), "%.3f %.3f %.3f %.3f %.3f %.3f %.2f %.2f\n", double(p.x), double(p.y), double(p.z), double(m.x), double(m.y), double(m.z), double(u.x), double(u.y)); it->text += t; };
        one(a, ua); one(b, ub); one(c, uc); ++it->n;
    }
    // (a0 a1: across at the first cut, b0 b1: at the second; s0 s1 along, x0 x1 across)
    void quad(const char* name, glm::vec3 a0, glm::vec3 a1, glm::vec3 b0, glm::vec3 b1, float s0, float s1, glm::vec2 xa, glm::vec2 xb) {
        tri(name, a0, a1, b1, { s0, xa.x }, { s0, xa.y }, { s1, xb.y }); tri(name, a0, b1, b0, { s0, xa.x }, { s1, xb.y }, { s1, xb.x });
    }
};
}  // namespace

float Line::length() const { float s = 0.0f; for (size_t i = 1; i < p.size(); ++i) s += glm::distance(p[i], p[i - 1]); return s; }

bool parse(std::string_view text, std::vector<Road>& out, std::string* error) {
    std::vector<Road> v;
    std::istringstream in{ std::string(text) };
    std::string line; int n = 0;
    const auto fail = [&](const std::string& why) { if (error) *error = "line " + std::to_string(n) + ": " + why; return false; };
    while (std::getline(in, line)) {
        ++n;
        if (const size_t h = line.find('#'); h != std::string::npos) line.resize(h);
        std::istringstream ls(line); std::string kw, w;
        if (!(ls >> kw)) continue;
        if (kw == "road") {
            Road r; if (!(ls >> r.name)) return fail("road <name>");
            if (v.size() >= size_t(kRoadsMost)) return fail("more than " + std::to_string(kRoadsMost) + " roads");
            v.push_back(std::move(r)); continue;
        }
        if (v.empty()) return fail("`" + kw + "` before any `road`");
        Road& r = v.back();
        if (kw == "via") {
            for (glm::vec2 p; ls >> p.x; ) {
                if (!(ls >> p.y) || !(std::abs(p.x) < 1500.0f && std::abs(p.y) < 1500.0f)) return fail("via <x> <z> ..: pairs, within 1500 m of the place's middle");
                if (!r.via.empty() && glm::distance(p, r.via.back()) < 1.0f) return fail("two points of a road on one spot");
                r.via.push_back(p);
            }
            if (!ls.eof()) return fail("via <x> <z> ..: numbers");
            if (r.via.size() > size_t(kPointsMost)) return fail("a road of more than " + std::to_string(kPointsMost) + " points");
        } else if (kw == "loop") r.loop = true;
        else if (kw == "turn") r.turn = true;
        else if (kw == "width") { if (!(ls >> r.width) || !(r.width >= 2.5f && r.width <= 12.0f)) return fail("width <m> (2.5 .. 12)"); }
        else if (kw == "surface") { if (!(ls >> w) || (w != "asphalt" && w != "dirt")) return fail("surface asphalt | dirt"); r.dirt = w == "dirt"; }
        else if (kw == "marks") { if (!(ls >> w) || (w != "none" && w != "middle" && w != "edges" && w != "both")) return fail("marks none | middle | edges | both"); r.middle = w == "middle" || w == "both"; r.edges = w == "edges" || w == "both"; }
        else if (kw == "cars") {
            if (!(ls >> r.cars) || r.cars < 0 || r.cars > kCarsMost) return fail("cars <n> (0 .. " + std::to_string(kCarsMost) + ") [limit <km/h>]");
            if (ls >> w) { float k = 0.0f; if (w != "limit" || !(ls >> k) || !(k >= 10.0f && k <= 110.0f)) return fail("limit <km/h> (10 .. 110)"); r.limit = k / 3.6f; }
        } else return fail("`" + kw + "` is not a word of a road");
    }
    bool cars = false; float all = 0.0f;
    for (Road& r : v) {
        if (r.via.size() < (r.loop ? 3u : 2u)) { if (error) *error = "road " + r.name + ": too few points"; return false; }
        if (r.loop && glm::distance(r.via.front(), r.via.back()) < 1.0f) r.via.pop_back();
        float len = r.loop ? glm::distance(r.via.front(), r.via.back()) : 0.0f;
        for (size_t i = 1; i < r.via.size(); ++i) len += glm::distance(r.via[i], r.via[i - 1]);
        all += len;
        if (r.cars > 0) {
            if (cars) { if (error) *error = "road " + r.name + ": cars drive on one road of a place"; return false; }
            if (r.width < 6.0f) { if (error) *error = "road " + r.name + ": two cars pass each other on 6 m or more"; return false; }
            if (len < (r.loop ? 160.0f : 70.0f)) { if (error) *error = "road " + r.name + ": too short for cars"; return false; }
            cars = true;
            if (!r.loop) r.turn = true;
        }
        if (r.loop) r.turn = false;
    }
    if (all > kLengthMost) { if (error) *error = std::to_string(int(all)) + " m of road - the most is " + std::to_string(int(kLengthMost)); return false; }
    out = std::move(v);
    return true;
}

bool build(const std::vector<Road>& roads, const std::function<float(glm::vec2)>& land, std::vector<Line>& out, std::vector<std::string>& said, std::string* error) {
    std::vector<Line> v;
    Field before;      // (the roads already laid: one that meets them lies at their height there)
    for (const Road& r : roads) {
        const Along A(curve(r.via, r.loop));
        const float L = A.s.back();
        Line l;
        l.name = r.name; l.dirt = r.dirt; l.loop = r.loop; l.turn = r.turn; l.cars = r.cars; l.limit = r.limit; l.half = 0.5f * r.width;
        l.middle = r.middle && !r.dirt; l.edges = r.edges && !r.dirt;
        // where its points are: even, and closer where it widens
        std::vector<float> s;
        const float a = r.turn ? -kTurnOut : 0.0f, b = L - a, in = r.turn ? kTurnIn : 0.0f;
        if (r.turn) for (float u = a; u < in - 0.5f; u += u < 0.0f ? 0.95f : 1.4f) s.push_back(u);
        const int k = std::max(1, int(std::lround((L - 2.0f * in) / kStep)));
        for (int i = 0; i <= k; ++i) s.push_back(in + (L - 2.0f * in) * float(i) / float(k));
        if (r.turn) { std::vector<float> e; for (float u = a; u < in - 0.5f; u += u < 0.0f ? 0.95f : 1.4f) e.push_back(b - (u - a)); s.insert(s.end(), e.rbegin(), e.rend()); }
        for (size_t i = 1; i < s.size(); ++i) if (s[i] <= s[i - 1]) { if (error) *error = "road " + r.name + ": too short for its turning places"; return false; }
        const size_t n = s.size();
        std::vector<glm::vec2> q(n); std::vector<float> y(n), pin(n, 0.0f);
        for (size_t i = 0; i < n; ++i) { q[i] = A.at(s[i]); l.w.push_back(!r.turn ? l.half : s[i] < in ? turn_half(-s[i], l.half) : s[i] > L - in ? turn_half(s[i] - L, l.half) : l.half); }
        if (r.loop) q[n - 1] = q[0];
        // how tight it is
        float tight = 1e9f; glm::vec2 where(0.0f);
        for (size_t i = 0; i + 2 < n || (r.loop && i + 1 < n); ++i) {
            const glm::vec2 p0 = q[i], p1 = q[(i + 1) % (n - (r.loop ? 1 : 0))], p2 = q[(i + 2) % (n - (r.loop ? 1 : 0))];
            const float ab = glm::distance(p0, p1), bc = glm::distance(p1, p2), ca = glm::distance(p2, p0), x = std::abs((p1.x - p0.x) * (p2.y - p0.y) - (p1.y - p0.y) * (p2.x - p0.x));
            if (x > 1e-4f) if (const float R = ab * bc * ca / (2.0f * x); R < tight) { tight = R; where = p1; }
        }
        if (tight < l.half + 1.0f) { if (error) *error = "road " + r.name + ": it folds over itself at " + std::to_string(int(where.x)) + " " + std::to_string(int(where.y)) + " - points further apart, or a wider bend"; return false; }
        if (tight < 12.0f && r.cars > 0) said.push_back("road " + r.name + ": a bend of " + std::to_string(int(tight)) + " m at " + std::to_string(int(where.x)) + " " + std::to_string(int(where.y)) + " - cars crawl round it");
        // its height: the land's, smoothed; as other roads where it meets them; held to a grade; level where cars turn
        std::vector<float> raw(n);
        for (size_t i = 0; i < n; ++i) {
            const glm::vec2 d = q[std::min(i + 1, n - 1)] - q[i ? i - 1 : 0], m = glm::length(d) > 1e-4f ? glm::vec2(-d.y, d.x) / glm::length(d) : glm::vec2(0.0f);
            raw[i] = (land(q[i]) + land(q[i] + m * l.half) + land(q[i] - m * l.half)) / 3.0f + kOver;
            float e, h; if (before.near_edge(q[i].x, q[i].y, e, h) && e < 0.8f) { raw[i] = h - 0.02f; pin[i] = 1.0f + std::max(-e, 0.0f); }      // (a hair under it: the first road's surface goes through)
        }
        // (a turning place lies level, and the road runs into it: its height is one before anything is smoothed)
        const auto level_ends = [&](std::vector<float>& h, float flat_to, float blend) {
            if (r.turn) for (const bool end : { false, true }) {
                float sum = 0.0f; int m = 0;
                for (size_t i = 0; i < n; ++i) if ((end ? L - s[i] : s[i]) < kTurnR) { sum += h[i]; ++m; }
                for (size_t i = 0; i < n; ++i) { const float u = end ? L - s[i] : s[i]; h[i] = glm::mix(sum / float(std::max(m, 1)), h[i], smooth((u - flat_to) / blend)); }
            }
        };
        y = raw;
        level_ends(y, 24.0f, 12.0f);
        for (int pass = 0; pass < 3; ++pass) {
            std::vector<float> t = y;
            for (size_t i = 0; i < n; ++i) {
                float sum = 0.0f, all = 0.0f;
                for (int j = -8; j <= 8; ++j) {
                    ptrdiff_t m = ptrdiff_t(i) + j;
                    if (r.loop) m = (m + ptrdiff_t(n) - 1) % ptrdiff_t(n - 1); else m = std::clamp<ptrdiff_t>(m, 0, ptrdiff_t(n) - 1);
                    const float g = std::exp(-float(j * j) / 32.0f) * (pin[size_t(m)] > 0.0f ? 41.0f : 1.0f);
                    sum += g * t[size_t(m)]; all += g;
                }
                y[i] = pin[i] > 0.0f ? raw[i] : sum / all;
            }
        }
        if (!r.loop && !r.turn) for (const bool end : { false, true }) {      // (its ends: on the ground there)
            const float off = end ? raw[n - 1] - y[n - 1] : raw[0] - y[0];
            float over = 25.0f;      // (as far as where it joins another road: from there on it lies at that road's height)
            for (size_t i = 0; i < n; ++i) if (pin[i] > 0.0f) over = std::min(over, std::max(end ? L - s[i] : s[i], 0.1f));
            for (size_t i = 0; i < n; ++i) y[i] += off * (1.0f - smooth((end ? L - s[i] : s[i]) / over));
        }
        hold_grade(y, s, r.cars > 0 ? 0.12f : 0.15f, r.loop);
        level_ends(y, kTurnR, 24.0f);
        float steep = 0.0f, dig = 0.0f;
        for (size_t i = 0; i < n; ++i) { if (i) steep = std::max(steep, std::abs(y[i] - y[i - 1]) / (s[i] - s[i - 1])); dig = std::max(dig, std::abs(y[i] - raw[i])); }
        if (dig > 6.0f) said.push_back("road " + r.name + ": up to " + std::to_string(int(dig)) + " m of cutting or bank - the land is rough there, another line may be better");
        if (steep > 0.15f) said.push_back("road " + r.name + ": " + std::to_string(int(steep * 100.0f)) + " % at its steepest");
        for (size_t i = 0; i < n; ++i) l.p.push_back({ q[i].x, y[i], q[i].y });
        // (an end on another road stops at its edge, and does not lie over it)
        if (!r.loop && !r.turn) {
            const float in_it = 1.8f;      // (pin: 1 and how far inside)
            size_t b0 = 0, e0 = n;
            while (b0 + 4 < e0 && pin[b0] > in_it && pin[b0 + 1] > in_it) ++b0;
            while (e0 > b0 + 4 && pin[e0 - 1] > in_it && pin[e0 - 2] > in_it) --e0;
            l.p = std::vector<glm::vec3>(l.p.begin() + ptrdiff_t(b0), l.p.begin() + ptrdiff_t(e0)); l.w = std::vector<float>(l.w.begin() + ptrdiff_t(b0), l.w.begin() + ptrdiff_t(e0));
        }
        if (r.loop) l.p[n - 1] = l.p[0];
        before.add(l, 8.0f);
        v.push_back(std::move(l));
    }
    out = std::move(v);
    return true;
}

uint64_t source_of(std::string_view t) { uint64_t h = 1469598103934665603ull; for (const char c : t) if (c != '\r') h = (h ^ uint8_t(c)) * 1099511628211ull; return h; }

std::string ways_text(const std::vector<Line>& lines, uint64_t source) {
    std::string o = "# Made by `vibe_sectors roads`: the roads' middle lines (x y z, half the width). Change the roads file, not this.\n";
    char b[200];
    std::snprintf(b, sizeof(b), "vibe-ways 1\nof %016llx\n", static_cast<unsigned long long>(source)); o += b;
    for (const Line& l : lines) {
        std::snprintf(b, sizeof(b), " half %.2f cars %d limit %.2f%s%s%s%s%s\n", double(l.half), l.cars, double(l.limit), l.dirt ? " dirt" : "", l.loop ? " loop" : "", l.turn ? " turn" : "", l.middle ? " middle" : "", l.edges ? " edges" : "");
        o += "road " + l.name + b;
        for (size_t i = 0; i < l.p.size(); ++i) { std::snprintf(b, sizeof(b), "p %.2f %.3f %.2f %.2f\n", double(l.p[i].x), double(l.p[i].y), double(l.p[i].z), double(l.w[i])); o += b; }
    }
    return o;
}

bool parse_ways(std::string_view text, std::vector<Line>& out, uint64_t* source, std::string* error) {
    std::vector<Line> v;
    std::istringstream in{ std::string(text) };
    std::string line; int n = 0; size_t points = 0; bool head = false;
    const auto fail = [&](const std::string& why) { if (error) *error = "line " + std::to_string(n) + ": " + why; return false; };
    while (std::getline(in, line)) {
        ++n;
        if (line.empty() || line[0] == '#') continue;
        std::istringstream ls(line); std::string kw, w;
        if (!(ls >> kw)) continue;
        if (kw == "vibe-ways") { int f = 0; if (!(ls >> f) || f != 1) return fail("vibe-ways 1"); head = true; }
        else if (!head) return fail("the first statement must be `vibe-ways 1`");
        else if (kw == "of") { if (!(ls >> w)) return fail("of <number>"); if (source) *source = std::strtoull(w.c_str(), nullptr, 16); }
        else if (kw == "road") {
            Line l; l.middle = l.edges = false;
            if (!(ls >> l.name)) return fail("road <name>");
            while (ls >> w) {
                if (w == "half") ls >> l.half; else if (w == "cars") ls >> l.cars; else if (w == "limit") ls >> l.limit;
                else if (w == "dirt") l.dirt = true; else if (w == "loop") l.loop = true; else if (w == "turn") l.turn = true;
                else if (w == "middle") l.middle = true; else if (w == "edges") l.edges = true; else return fail("road: `" + w + "`");
            }
            if (!(l.half >= 1.0f && l.half <= 6.5f) || l.cars < 0 || l.cars > kCarsMost || !(l.limit >= 2.0f && l.limit <= 32.0f) || v.size() >= size_t(kRoadsMost)) return fail("a road out of bounds");
            v.push_back(std::move(l));
        } else if (kw == "p") {
            glm::vec3 p; float h = 0.0f;
            if (v.empty() || !(ls >> p.x >> p.y >> p.z >> h) || !(std::abs(p.x) < 1600.0f && std::abs(p.z) < 1600.0f && std::abs(p.y) < 2000.0f && h >= 0.0f && h < 14.0f)) return fail("p <x> <y> <z> <half>");
            if (++points > 6000) return fail("too many points");
            v.back().p.push_back(p); v.back().w.push_back(h);
        } else return fail("`" + kw + "`");
    }
    for (const Line& l : v) {
        if (l.p.size() < 4 || (l.cars > 0 && l.length() < 60.0f)) { if (error) *error = "road " + l.name + ": too short"; return false; }
        for (size_t i = 1; i < l.p.size(); ++i) if (const float d = glm::distance(flat(l.p[i]), flat(l.p[i - 1])); d < 0.05f || d > 12.0f) { if (error) *error = "road " + l.name + ": its points are not a line"; return false; }
        if (l.loop && glm::distance(l.p.front(), l.p.back()) > 0.1f) { if (error) *error = "road " + l.name + ": a loop that is open"; return false; }
    }
    out = std::move(v);
    return true;
}

std::string mesh_text(const std::vector<Line>& lines) {
    Text T;
    for (const Line& l : lines) {
        const std::vector<glm::vec2> m = across(l);
        const char* const near_m = l.dirt ? "s.r_dirt" : "s.r_asphalt", * const far_m = l.dirt ? "l2.r_dirt" : "l2.r_asphalt";
        std::vector<float> s(l.p.size(), 0.0f);
        for (size_t i = 1; i < l.p.size(); ++i) s[i] = s[i - 1] + glm::distance(l.p[i], l.p[i - 1]);
        const auto at = [&](size_t i, float x, float up) { return glm::vec3(l.p[i].x + m[i].x * x, l.p[i].y + up, l.p[i].z + m[i].y * x); };
        for (size_t i = 1; i < l.p.size(); ++i) {
            const size_t a = i - 1; const float wa = l.w[a], wb = l.w[i];
            // its two halves, and the gravel beside them
            const auto side = [&](float from, float to) {      // (gravel, on both sides: from .. to outside its edge)
                const float d0 = -verge_drop(from), d1 = -verge_drop(to);
                T.quad("s.r_verge", at(a, -wa - to, d1), at(a, -wa - from, d0), at(i, -wb - to, d1), at(i, -wb - from, d0), s[a], s[i], { -wa - to, -wa - from }, { -wb - to, -wb - from });
                T.quad("s.r_verge", at(a, wa + from, d0), at(a, wa + to, d1), at(i, wb + from, d0), at(i, wb + to, d1), s[a], s[i], { wa + from, wa + to }, { wb + from, wb + to });
            };
            side(0.0f, kShoulder); side(kShoulder, kVerge);
            T.quad(near_m, at(a, -wa, 0), at(a, 0, kCrown), at(i, -wb, 0), at(i, 0, kCrown), s[a], s[i], { -wa, 0 }, { -wb, 0 });
            T.quad(near_m, at(a, 0, kCrown), at(a, wa, 0), at(i, 0, kCrown), at(i, wb, 0), s[a], s[i], { 0, wa }, { 0, wb });
        }
        // its paint, a little over it: a line along each edge (round the turning places too), 3 m of every 9 along the middle
        const auto stripe = [&](size_t a, size_t b, float xa, float xb, float half) {
            const float ua = kCrown * (1.0f - std::abs(xa) / std::max(l.w[a], 0.1f)) + 0.014f, ub = kCrown * (1.0f - std::abs(xb) / std::max(l.w[b], 0.1f)) + 0.014f;
            T.quad("s.r_paint", at(a, xa - half, ua), at(a, xa + half, ua), at(b, xb - half, ub), at(b, xb + half, ub), s[a], s[b], { 0, 2 * half }, { 0, 2 * half });
        };
        if (l.edges) for (size_t i = 1; i < l.p.size(); ++i) for (const float e : { -1.0f, 1.0f })
            if (l.w[i - 1] > 0.6f && l.w[i] > 0.6f) stripe(i - 1, i, e * (l.w[i - 1] - 0.22f), e * (l.w[i] - 0.22f), 0.055f);
        if (l.middle) for (size_t i = 1; i < l.p.size(); ++i) {
            if (l.w[i] > l.half + 0.3f || l.w[i - 1] > l.half + 0.3f) continue;
            const float at0 = std::fmod(0.5f * (s[i - 1] + s[i]), 9.0f);
            if (at0 < 3.2f) stripe(i - 1, i, 0.0f, 0.0f, 0.06f);
        }
        // from far: every fourth cut, a hand over the ground (the far ground is coarser than the near)
        for (size_t a = 0; a + 1 < l.p.size();) {
            size_t b = std::min(a + (l.w[a] == l.half ? 4 : 2), l.p.size() - 1);
            T.quad(far_m, at(a, -l.w[a], 0.10f), at(a, l.w[a], 0.10f), at(b, -l.w[b], 0.10f), at(b, l.w[b], 0.10f), s[a], s[b], { -l.w[a], l.w[a] }, { -l.w[b], l.w[b] });
            a = b;
        }
    }
    std::string o;
    for (const Text::G& g : T.g) o += "mesh " + g.name + " " + std::to_string(g.n) + "\n" + g.text;
    return o;
}

std::string col_text(const std::vector<Line>& lines) {
    std::string o = "# Made by `vibe_sectors roads`: nothing grows on the roads.\n";
    char b[160];
    for (const Line& l : lines) for (size_t a = 0; a + 1 < l.p.size();) {
        // (as far as one straight strip covers it)
        size_t e = a + 1;
        const bool wide = l.w[a] > l.half + 0.3f;
        while (e + 1 < l.p.size() && e - a < 8 && !wide && l.w[e + 1] < l.half + 0.3f) {
            const glm::vec2 p = flat(l.p[a]), q = flat(l.p[e + 1]), d = glm::normalize(q - p);
            bool ok = true;
            for (size_t k = a + 1; k <= e && ok; ++k) { const glm::vec2 r = flat(l.p[k]) - p; ok = std::abs(r.x * d.y - r.y * d.x) < 0.15f; }
            if (!ok) break;
            ++e;
        }
        std::snprintf(b, sizeof(b), "deck %.2f %.2f %.2f %.2f %.2f\n", double(l.p[a].x), double(l.p[a].z), double(l.p[e].x), double(l.p[e].z), double(2.0f * std::max(l.w[a], l.w[e]) + 0.5f)); o += b;
        a = e;
    }
    return o;
}

void Field::add(const Line& l, float reach, const std::function<glm::vec3(glm::vec3)>& to) {
    reach_ = std::max(reach_, reach);
    for (size_t i = 1; i < l.p.size(); ++i) {
        const glm::vec3 a = to ? to(l.p[i - 1]) : l.p[i - 1], b = to ? to(l.p[i]) : l.p[i];
        const uint32_t k = uint32_t(seg_.size());
        seg_.push_back({ flat(a), flat(b), a.y, b.y, l.w[i - 1], l.w[i], l.dirt });
        const float r = std::max(l.w[i - 1], l.w[i]) + reach;
        const glm::vec4 bx(std::min(a.x, b.x) - r, std::min(a.z, b.z) - r, std::max(a.x, b.x) + r, std::max(a.z, b.z) + r);
        all_ = { std::min(all_.x, bx.x), std::min(all_.y, bx.y), std::max(all_.z, bx.z), std::max(all_.w, bx.w) };
        for (int cz = int(std::floor(bx.y / 16.0f)); cz <= int(std::floor(bx.w / 16.0f)); ++cz)
            for (int cx = int(std::floor(bx.x / 16.0f)); cx <= int(std::floor(bx.z / 16.0f)); ++cx) grid_[key(cx, cz)].push_back(k);
    }
}
bool Field::find(float x, float z, float& out, float& y, bool* dirt) const {
    const auto it = grid_.find(key(int(std::floor(x / 16.0f)), int(std::floor(z / 16.0f))));
    if (it == grid_.end()) return false;
    const glm::vec2 p(x, z);
    float best = 1e9f;
    for (const uint32_t k : it->second) {
        const Seg& s = seg_[k];
        const glm::vec2 d = s.b - s.a;
        const float t = std::clamp(glm::dot(p - s.a, d) / std::max(glm::dot(d, d), 1e-9f), 0.0f, 1.0f), w = s.wa + (s.wb - s.wa) * t, e = glm::distance(p, s.a + d * t) - w;
        if (e < best) { best = e; if (dirt) *dirt = s.dirt; y = s.ya + (s.yb - s.ya) * t + (e < 0.0f && w > 0.01f ? kCrown * std::min(-e / w, 1.0f) : 0.0f); }
    }
    out = best;
    return best < reach_;
}

float ground_delta(const Field& f, float x, float z, float land) {
    float d = 0.0f, y = 0.0f;
    if (!f.near_edge(x, z, d, y)) return 0.0f;
    const float want = y - kOver - kCrown * std::clamp(-d / 3.0f, 0.0f, 1.0f) - land, flat_to = 1.9f;      // (level past its verge: the samples lie 1.2 m apart)
    const float over = std::clamp(4.0f + 2.4f * std::abs(want), 5.0f, kGroundReach - flat_to - 1.0f);
    return want * (1.0f - smooth((d - flat_to) / over));
}

std::vector<glm::vec3> course(const Line& l) {
    std::vector<glm::vec3> v;
    if (l.loop || !l.turn) { v = l.p; return v; }
    // the middle line without what lies past the turning places' middles
    std::vector<float> s(l.p.size(), 0.0f);
    for (size_t i = 1; i < l.p.size(); ++i) s[i] = s[i - 1] + glm::distance(flat(l.p[i]), flat(l.p[i - 1]));
    const float L = s.back() - 2.0f * kTurnOut;
    const auto at = [&](float u, glm::vec3& p, glm::vec2& d) {
        u += kTurnOut;
        const size_t i = size_t(std::clamp<ptrdiff_t>(std::upper_bound(s.begin(), s.end(), u) - s.begin() - 1, 0, ptrdiff_t(s.size()) - 2));
        p = glm::mix(l.p[i], l.p[i + 1], std::clamp((u - s[i]) / std::max(s[i + 1] - s[i], 1e-5f), 0.0f, 1.0f));
        const glm::vec2 a = flat(l.p[i ? i - 1 : 0]), b = flat(l.p[std::min(i + 2, l.p.size() - 1)]);
        d = glm::normalize(b - a);
    };
    for (const bool back : { false, true }) {
        // along the middle ...
        for (float u = kTurnIn; u < L - kTurnIn; u += 2.0f) { glm::vec3 p; glm::vec2 d; at(back ? L - u : u, p, d); v.push_back(p); }
        // ... and round: out to the right, a half circle to the left, in again (the way the end lies)
        glm::vec3 C, q; glm::vec2 d, e; at(back ? 0.0f : L, C, d); if (back) d = -d;
        const glm::vec2 right(-d.y, d.x);
        const auto put = [&](float u, float x) { v.push_back({ C.x + d.x * u + right.x * x, C.y, C.z + d.y * u + right.y * x }); };
        const auto side = [&](float u, float k) {      // (before its middle: beside the middle line as it lies, bent or not)
            at(back ? -u : L + u, q, e); if (back) e = -e;
            const float x = k * kTurnR * smooth((u + kTurnIn) / kTurnIn);
            v.push_back({ q.x - e.y * x, q.y, q.z + e.x * x });
        };
        for (float u = -kTurnIn; u < -0.5f; u += 1.4f) side(u, 1.0f);
        for (int k = 0; k <= 12; ++k) { const float t = 3.14159265f * float(k) / 12.0f; put(kTurnR * std::sin(t), kTurnR * std::cos(t)); }
        for (float u = -1.4f; u > -kTurnIn + 0.5f; u -= 1.4f) side(u, -1.0f);
    }
    v.push_back(v.front());
    return v;
}

void triangles(const Line& l, const std::function<glm::vec3(glm::vec3)>& to, std::vector<glm::vec3>& out) {
    const std::vector<glm::vec2> m = across(l);
    const auto at = [&](size_t i, float x, float up) { const glm::vec3 p(l.p[i].x + m[i].x * x, l.p[i].y + up, l.p[i].z + m[i].y * x); return to ? to(p) : p; };
    const auto tri = [&](glm::vec3 a, glm::vec3 b, glm::vec3 c) { const glm::vec3 n = glm::cross(b - a, c - a); if (glm::length(n) < 1e-5f) return; if (n.y < 0.0f) std::swap(b, c); out.push_back(a); out.push_back(b); out.push_back(c); };
    for (size_t i = 1; i < l.p.size(); ++i) {
        const float a = l.w[i - 1], b = l.w[i];
        const float xa[7] = { -a - kVerge, -a - kShoulder, -a, 0.0f, a, a + kShoulder, a + kVerge }, xb[7] = { -b - kVerge, -b - kShoulder, -b, 0.0f, b, b + kShoulder, b + kVerge };
        const float up[7] = { -kVergeDrop, -kShoulderDrop, 0.0f, kCrown, 0.0f, -kShoulderDrop, -kVergeDrop };
        for (int k = 0; k < 6; ++k) {
            const glm::vec3 a0 = at(i - 1, xa[k], up[k]), a1 = at(i - 1, xa[k + 1], up[k + 1]), b0 = at(i, xb[k], up[k]), b1 = at(i, xb[k + 1], up[k + 1]);
            tri(a0, a1, b1); tri(a0, b1, b0);
        }
    }
}

}  // namespace vibe::sector_roads
