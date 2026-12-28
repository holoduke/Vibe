// WHO LIVES IN THE PLANET'S OWN VILLAGES (2026-12-28; settlements.h people_text): the `village.nav` of a village's package - the
// ways its people walk, a home behind every door, where there is something to do. The same kind of file a hosted place has
// (docs/systems/hosting-a-sector.md "Its people"); vk_engine/places/sector_people.cpp makes the people of it.
//
// The lanes are ways as they lie. From every door the shortest way that goes through nothing is looked for to the lanes: along
// straight lines between the corners of what stands about (a visibility graph; some hundred points, a few ms on a worker). What
// of it nobody needs is not written. By the same dice as the village itself: the same people's places on every machine.
#include "engine/settlements.h"

#include "engine/place_plots.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <queue>

namespace vibe::settlements {
namespace {

constexpr float kSide = 0.34f;      // m a walker's middle keeps from a wall
constexpr float kSight = 34.0f;     // m: the longest straight way beside the lanes

struct N { glm::vec3 p{0.0f}; bool lane = false, keep = false; std::vector<std::pair<int, float>> to; int from = -1; float cost = 1e30f; };

bool inside(glm::vec4 b, glm::vec2 p, float o) { return p.x > b.x - o && p.x < b.z + o && p.y > b.y - o && p.y < b.w + o; }
bool crosses(glm::vec4 b, glm::vec2 a, glm::vec2 c, float o) {
    float t0 = 0.0f, t1 = 1.0f;
    const glm::vec2 d = c - a, lo(b.x - o, b.y - o), hi(b.z + o, b.w + o);
    for (int k = 0; k < 2; ++k) {
        if (std::abs(d[k]) < 1e-6f) { if (a[k] <= lo[k] || a[k] >= hi[k]) return false; continue; }
        float u = (lo[k] - a[k]) / d[k], w = (hi[k] - a[k]) / d[k];
        if (u > w) std::swap(u, w);
        t0 = std::max(t0, u); t1 = std::min(t1, w);
        if (t0 >= t1) return false;
    }
    return true;
}
float yaw_of(glm::vec3 d) { return std::atan2(d.x, -d.z); }      // (0 north, a quarter turn east)

}  // namespace

std::string people_text(const Village& v, const Kit& kit) {
    // ---- what stands in the way
    std::vector<glm::vec4> solid;
    const auto placed = [](const Plot& p) { return plots::Placement{ p.at, p.turns, p.mirror }; };
    const auto box_of = [&](const Plot& p, glm::vec4 b) {
        glm::vec3 lo, hi; plots::box_to_site(placed(p), { b.x, 0.0f, b.y }, { b.z, 0.0f, b.w }, lo, hi);
        return glm::vec4(lo.x, lo.z, hi.x, hi.z);
    };
    for (const Plot& p : v.plots) {
        const Piece& c = kit.pieces[size_t(p.piece)];
        if (!c.solids.empty()) for (const glm::vec4& b : c.solids) solid.push_back(box_of(p, b));
        else if (c.role == "tree") solid.push_back({ p.at.x - 0.4f, p.at.z - 0.4f, p.at.x + 0.4f, p.at.z + 0.4f });
        else if (c.role != "jetty" && c.role != "centre") solid.push_back(box_of(p, c.box));
    }
    for (const Rail& q : v.rails) solid.push_back({ std::min(q.a.x, q.b.x) - 0.2f, std::min(q.a.y, q.b.y) - 0.2f, std::max(q.a.x, q.b.x) + 0.2f, std::max(q.a.y, q.b.y) + 0.2f });
    const auto free_at = [&](glm::vec2 p, float o) { for (const glm::vec4& b : solid) if (inside(b, p, o)) return false; return true; };
    const auto clear = [&](glm::vec2 a, glm::vec2 b) { for (const glm::vec4& s : solid) if (crosses(s, a, b, kSide)) return false; return true; };
    const auto flat = [](glm::vec3 p) { return glm::vec2(p.x, p.z); };
    const auto ground = [&](glm::vec2 p) { return glm::vec3(p.x, v.height_at(p), p.y); };

    // ---- the points: along the lanes, before the doors, at the corners
    std::vector<N> n;
    const auto add = [&](glm::vec3 p, bool lane) { N q; q.p = p; q.lane = lane; n.push_back(std::move(q)); return int(n.size()) - 1; };
    const auto join = [&](int a, int b, float k) { const float d = k * glm::distance(flat(n[size_t(a)].p), flat(n[size_t(b)].p)); n[size_t(a)].to.push_back({ b, d }); n[size_t(b)].to.push_back({ a, d }); };
    struct End { int at; glm::vec2 out; };
    struct Beside { int at; glm::vec2 side; float half; };
    std::vector<End> ends; std::vector<Beside> beside; std::vector<std::pair<int, int>> lanes;
    for (const Path& p : v.paths) {
        const std::vector<glm::vec2> q = curve(p);
        int was = -1, first = -1; glm::vec2 last(0.0f), second(0.0f);
        for (size_t i = 0; i < q.size(); i = i + 1 == q.size() ? i + 1 : std::min(i + 2, q.size() - 1)) {
            if (!free_at(q[i], kSide)) { was = -1; continue; }
            const int k = add(ground(q[i]), true);
            if (was >= 0 && clear(last, q[i])) { join(was, k, 0.6f); lanes.push_back({ was, k }); }
            if (first < 0) first = k; else if (glm::length(second) == 0.0f) second = q[i];
            const glm::vec2 d = glm::normalize(q[std::min(i + 1, q.size() - 1)] - q[i ? i - 1 : 0]);
            if (p.width > 2.7f) beside.push_back({ k, { -d.y, d.x }, 0.5f * p.width });
            last = q[i]; was = k;
        }
        if (p.width > 2.7f && first >= 0 && was != first) { ends.push_back({ first, glm::normalize(flat(n[size_t(first)].p) - flat(n[size_t(was)].p)) }); ends.push_back({ was, -ends.back().out }); }
    }
    if (n.empty()) return {};
    const size_t lane_n = n.size();
    struct Chain { int plot, front; std::vector<glm::vec3> p; };
    std::vector<Chain> chains;
    for (size_t i = 0; i < v.plots.size(); ++i) {
        const Piece& c = kit.pieces[size_t(v.plots[i].piece)];
        if (c.way.empty()) continue;
        Chain h; h.plot = int(i);
        for (const glm::vec3& w : c.way) h.p.push_back(plots::to_site(placed(v.plots[i]), w));
        if (c.role != "jetty") h.p[0].y = v.height_at(flat(h.p[0]));
        if (!free_at(flat(h.p[0]), 0.05f)) continue;      // (something else stands before its door)
        h.front = add(h.p[0], false);
        chains.push_back(std::move(h));
    }
    for (const glm::vec4& b : solid) for (int k = 0; k < 4; ++k) {
        const glm::vec2 p(k & 1 ? b.z + 0.8f : b.x - 0.8f, k & 2 ? b.w + 0.8f : b.y - 0.8f);
        if (free_at(p, kSide) && inside(v.ground, p, 2.0f)) add(ground(p), false);
    }
    for (size_t a = 0; a < n.size(); ++a) for (size_t b = std::max(a + 1, lane_n); b < n.size(); ++b)
        if (const glm::vec2 p = flat(n[a].p), q = flat(n[b].p); glm::distance(p, q) < kSight && clear(p, q)) join(int(a), int(b), 1.0f);
    // (two lanes that meet without a common point)
    for (size_t a = 0; a < lane_n; ++a) for (size_t b = a + 1; b < lane_n; ++b)
        if (const glm::vec2 p = flat(n[a].p), q = flat(n[b].p); glm::distance(p, q) < 7.0f && clear(p, q)) join(int(a), int(b), 1.0f);

    // ---- the shortest way of each to the middle; what lies on one of them is kept
    int root = 0;
    for (size_t i = 1; i < lane_n; ++i) if (glm::length(flat(n[i].p)) < glm::length(flat(n[size_t(root)].p))) root = int(i);
    std::priority_queue<std::pair<float, int>, std::vector<std::pair<float, int>>, std::greater<>> q;
    n[size_t(root)].cost = 0.0f; n[size_t(root)].keep = true; q.push({ 0.0f, root });
    while (!q.empty()) {
        const auto [c, i] = q.top(); q.pop();
        if (c > n[size_t(i)].cost) continue;
        for (const auto& [k, d] : n[size_t(i)].to) if (c + d < n[size_t(k)].cost) { n[size_t(k)].cost = c + d; n[size_t(k)].from = i; q.push({ c + d, k }); }
    }
    const auto reached = [&](int i) { return i >= 0 && n[size_t(i)].cost < 1e29f; };
    const auto keep = [&](int i) { for (; i >= 0 && !n[size_t(i)].keep; i = n[size_t(i)].from) n[size_t(i)].keep = true; };
    for (size_t i = 0; i < lane_n; ++i) if (reached(int(i))) keep(int(i));
    for (const Chain& h : chains) if (reached(h.front)) keep(h.front);

    std::string o = "# Who lives here: the ways, the homes, what there is to do (docs/systems/hosting-a-sector.md \"Its people\").\n";
    char b[220];
    const auto put = [&](const char* f, auto... a) { std::snprintf(b, sizeof(b), f, a...); o += b; };
    for (size_t i = 0; i < n.size(); ++i) if (n[i].keep) put("node n%d %.2f %.2f %.2f\n", int(i), double(n[i].p.x), double(n[i].p.y), double(n[i].p.z));
    for (size_t i = 0; i < n.size(); ++i) if (n[i].keep && n[i].from >= 0) put("link n%d n%d\n", int(i), n[i].from);
    for (const auto& [x, y] : lanes) if (n[size_t(x)].keep && n[size_t(y)].keep && n[size_t(x)].from != y && n[size_t(y)].from != x) put("link n%d n%d\n", x, y);

    // ---- the houses: from the step to the room behind the door; a seat on the porch; the work of a shed, a barn, a field
    int homes = 0, work = 0; std::string jobs;
    for (const Chain& h : chains) {
        if (!reached(h.front)) continue;
        const Plot& p = v.plots[size_t(h.plot)]; const Piece& c = kit.pieces[size_t(p.piece)];
        const auto at = [&](glm::vec3 l) { return plots::to_site(placed(p), l); };
        const auto turn = [&](glm::vec3 l, float yaw) { return yaw_of(at(l + glm::vec3(std::sin(yaw), 0.0f, -std::cos(yaw))) - at(l)); };
        for (size_t k = 1; k < h.p.size(); ++k) {
            put("node h%d_%d %.2f %.2f %.2f\n", h.plot, int(k), double(h.p[k].x), double(h.p[k].y), double(h.p[k].z));
            if (k == 1) put("link h%d_1 n%d\n", h.plot, h.front); else put("link h%d_%d h%d_%d\n", h.plot, int(k), h.plot, int(k) - 1);
        }
        if (c.home && h.p.size() > 1) { const glm::vec3 e = h.p.back(); put("spot porch%d %.2f %.2f %.2f %.2f\n", homes++, double(e.x), double(e.y), double(e.z), double(yaw_of(e - h.p[h.p.size() - 2]))); }
        for (size_t k = 0; k < c.sits.size(); ++k) {
            const Piece::Sit& s = c.sits[k]; const glm::vec3 e = at(s.node), t = at(s.p);
            int best = 1; for (int j = 1; j < int(h.p.size()); ++j) if (glm::distance(h.p[size_t(j)], e) < glm::distance(h.p[size_t(best)], e)) best = j;
            put("node s%d_%d %.2f %.2f %.2f\n", h.plot, int(k), double(e.x), double(e.y), double(e.z));
            put("link s%d_%d h%d_%d\n", h.plot, int(k), h.plot, best);
            put("seat bench %.2f %.2f %.2f %.2f\n", double(t.x), double(t.y), double(t.z), double(turn(s.p, s.yaw)));
        }
        for (const Piece::Stand& s : c.stands) {
            const glm::vec3 t = at(s.p), a = at(s.aim);
            const bool job = s.kind != "terrace" && s.kind != "group";
            std::snprintf(b, sizeof(b), "spot %s %.2f %.2f %.2f %.2f %.2f %.2f %.2f\n", s.kind.c_str(), double(t.x), double(t.y), double(t.z), double(turn(s.p, s.yaw)), double(a.x), double(a.y), double(a.z));
            (job ? jobs : o) += b; work += job;
        }
    }
    o += jobs;
    if (homes == 0) return {};

    // ---- where they meet, where they look out, where the dog is walked: on the lanes, by the dice
    uint64_t dice = v.sector.v * 0x9E3779B97F4A7C15ull + 77u;
    const auto roll = [&](int m) { dice ^= dice >> 30; dice *= 0xBF58476D1CE4E5B9ull; dice ^= dice >> 27; return int((dice >> 13) % uint64_t(m)); };
    for (size_t i = beside.size(); i > 1; --i) std::swap(beside[i - 1], beside[size_t(roll(int(i)))]);
    std::vector<glm::vec2> taken;
    const auto apart = [&](glm::vec2 p, float d) { for (const glm::vec2& t : taken) if (glm::distance(t, p) < d) return false; return true; };
    int groups = 0, looks = 0;
    for (const Beside& s : beside) {
        const glm::vec2 p = flat(n[size_t(s.at)].p);
        if (groups >= std::clamp(homes / 4, 1, 3) || !n[size_t(s.at)].keep || !free_at(p, 1.6f) || !apart(p, 16.0f)) continue;
        taken.push_back(p); ++groups;
        const float a0 = 0.1f * float(roll(63));
        for (int k = 0; k < 3; ++k) {
            const glm::vec2 e(std::sin(a0 + 2.0944f * float(k)), -std::cos(a0 + 2.0944f * float(k))), t = p + e * 0.72f;
            put("spot group %.2f %.2f %.2f %.2f\n", double(t.x), double(v.height_at(t)), double(t.y), double(std::remainder(a0 + 2.0944f * float(k) + 3.14159265f, 6.2831853f)));
        }
    }
    const glm::vec3 sea = plots::turned(glm::vec3(0.0f, 0.0f, 1.0f), v.turns);
    for (const Beside& s : beside) {
        if (looks >= std::clamp(homes, 3, 10) || !n[size_t(s.at)].keep) continue;
        const glm::vec2 p = flat(n[size_t(s.at)].p), side = roll(2) ? s.side : -s.side, t = p + side * (s.half + 0.45f);
        if (!free_at(t, 0.5f) || !clear(p, t) || !apart(t, 5.0f)) continue;
        taken.push_back(t); ++looks;
        glm::vec2 d = v.kind == Kind::Coast ? flat(sea) : glm::length(t) > 1.0f ? glm::normalize(t) : side;
        if (v.kind != Kind::Coast && roll(3) == 0) d = -d;      // (one in three looks back over the square)
        put("spot terrace %.2f %.2f %.2f %.2f %.2f %.2f %.2f\n", double(t.x), double(v.height_at(t)), double(t.y), double(yaw_of({ d.x, 0.0f, d.y })), double(t.x + 30.0f * d.x), double(v.height_at(t) + 1.0f), double(t.y + 30.0f * d.y));
    }
    for (const End& e : ends) if (n[size_t(e.at)].keep) { const glm::vec3 p = n[size_t(e.at)].p; put("spot dogwalk %.2f %.2f %.2f %.2f\n", double(p.x), double(p.y), double(p.z), double(yaw_of({ e.out.x, 0.0f, e.out.y }))); }
    put("villagers %d\n", std::clamp((homes * 3 + 1) / 2, 2, 20));
    (void)work;
    return o;
}

}  // namespace vibe::settlements
