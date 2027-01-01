#pragma once
// HOW THE ARMED PEOPLE THINK AHEAD (2027-01-01, the owner: "work on the AI, path calculating. Hiding spots and strategies. When fighting
// with cops and military personnel"). Three things combat_ai.h's one man did not do:
//
//   THE WAY     (pick_way) from where he is to where he wants to be there is more than one way. Each is measured: how long it is, and how
//               many metres of it the target can see - a metre in the open counts as several behind something. So he goes round behind the
//               parked cars, not across the square, when that is not much further.
//   HIDING      (SearchBoard) somebody they lost is not looked for at random: every place near where he was last seen that could hide him
//   PLACES      is on one list, the likely ones first (near, out of their sight, the way he was running). Each of them takes one, goes
//               there, looks, and it is off the list - for all of them. With time he can be further away: the list grows outward.
//   THE PART    (part_of) from three on they do not all do the same: one goes round each side - until he really stands at the target's
//   EACH PLAYS  side, not once and then no more -, one with a clear view stays and keeps his gun on the place, the rest close in. Soldiers
//               keep firing at where he was while their own run; the police do not fire at what they do not see. Hurt and alone: back,
//               behind something, and help is called for.
//
// No engine types (tests/test_tactics.cpp).
#include <glm/glm.hpp>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <vector>

#include "npc/nav_query.h"

namespace vibe::npc::combat {

// ---------------------------------------------------------------------------------------------- what stands there
// A car: it is not in the navigation's sight lines (cars move). Its middle on the ground, the way it points, half its length and width, its
// top; bonnet and boot for who hides behind it, its number (CoverPoint::vehicle).
struct Block { glm::vec3 mid{0.0f}; float yaw = 0.0f, hl = 2.3f, hw = 0.92f, top = 1.42f, bonnet = 0.95f, boot = 1.08f; int id = -1; };
// Does the line from p to q meet it, made `grow` larger all round? Not when one of the two is in it (he stands beside it).
inline bool cut(const Block& b, glm::vec3 p, glm::vec3 q, float grow) {
    const glm::vec2 f(std::sin(b.yaw), -std::cos(b.yaw)), r(-f.y, f.x), a(p.x - b.mid.x, p.z - b.mid.z), c(q.x - b.mid.x, q.z - b.mid.z);
    const float h[2] = { b.hl + grow, b.hw + grow }, o[2] = { glm::dot(a, f), glm::dot(a, r) }, e[2] = { glm::dot(c, f), glm::dot(c, r) };
    if ((std::abs(o[0]) < h[0] && std::abs(o[1]) < h[1]) || (std::abs(e[0]) < h[0] && std::abs(e[1]) < h[1])) return false;
    float t0 = 0.0f, t1 = 1.0f;
    for (int k = 0; k < 2; ++k) {
        const float d = e[k] - o[k];
        if (std::abs(d) < 1e-6f) { if (std::abs(o[k]) > h[k]) return false; continue; }
        float u = (-h[k] - o[k]) / d, v = (h[k] - o[k]) / d; if (u > v) std::swap(u, v);
        t0 = std::max(t0, u); t1 = std::min(t1, v);
        if (t0 > t1) return false;
    }
    return std::min(p.y + (q.y - p.y) * t0, p.y + (q.y - p.y) * t1) < b.mid.y + b.top;
}
// The navigation's answers with the cars put in.
struct WithBlocks final : NavQuery {
    NavQuery& q; const std::vector<Block>& b;
    WithBlocks(NavQuery& nav, const std::vector<Block>& blocks) : q(nav), b(blocks) {}
    bool any(glm::vec3 p, glm::vec3 c, float grow) const { for (const Block& x : b) if (cut(x, p, c, grow)) return true; return false; }
    uint32_t request_path(glm::vec3 p, glm::vec3 c, float r) override { return q.request_path(p, c, r); }
    bool path_ready(uint32_t id, std::vector<glm::vec3>& out) override { return q.path_ready(id, out); }
    bool raycast_walkable(glm::vec3 p, glm::vec3 c) override { return !any(p, c, 0.30f) && q.raycast_walkable(p, c); }
    bool meshed(glm::vec3 p) override { return q.meshed(p); }
    bool line_clear(glm::vec3 p, glm::vec3 c) override { return !any(p, c, 0.0f) && q.line_clear(p, c); }
    void cover_candidates(glm::vec3 c, float r, std::vector<CoverPoint>& out) override { q.cover_candidates(c, r, out); }
};

// ---------------------------------------------------------------------------------------------- the way
constexpr float kOpenCosts = 2.5f;         // a metre of the way he can be seen on counts as this many more
constexpr float kLongest = 1.9f;           // times the straight line, and ...
constexpr float kLongestPlus = 14.0f;      // ... metres: no further round than that
constexpr float kAside = 1.25f;            // ... and further round than this only when it hides him
constexpr float kWaySample = 3.0f;         // m between the points of a way that are looked at

struct Way { std::vector<glm::vec3> p; float length = 0.0f, open = 0.0f; bool ok = false; float cost() const { return length + kOpenCosts * open; } };

inline float flat_dist(glm::vec3 a, glm::vec3 b) { return glm::length(glm::vec2(a.x - b.x, a.z - b.z)); }

// How much of it (its length is known) somebody whose eye is at `eye` sees of who walks there bent over. Not looked at to the end when it
// costs more than `most` already.
inline void measure(Way& w, glm::vec3 eye, NavQuery& nav, float most = 1e9f) {
    w.open = 0.0f;
    for (size_t i = 1; i < w.p.size() && w.cost() < most; ++i) {
        const float l = flat_dist(w.p[i - 1], w.p[i]);
        const int n = std::max(1, int(l / kWaySample + 0.5f));
        for (int k = 0; k < n; ++k) {
            const glm::vec3 q = glm::mix(w.p[i - 1], w.p[i], (float(k) + 0.5f) / float(n)) + glm::vec3(0.0f, 1.05f, 0.0f);
            if (nav.line_clear(eye, q)) w.open += l / float(n);
        }
    }
}

// The best of: straight there, past one point to either side of the middle, past two. `ground`: the height there. Not ok: no way was found
// that can be walked (the caller has the navigation's own). It asks the world under a hundred lines at the most: once per move, not per frame.
template <class Ground>
Way pick_way(glm::vec3 from, glm::vec3 to, glm::vec3 threat_eye, NavQuery& nav, Ground&& ground) {
    Way best;
    const float straight = flat_dist(from, to);
    const auto try_way = [&](std::initializer_list<glm::vec3> pts) {
        Way w; w.p = pts; w.length = 0.0f;
        for (size_t i = 1; i < w.p.size(); ++i) w.length += flat_dist(w.p[i - 1], w.p[i]);
        if (w.length > kLongest * straight + kLongestPlus || (best.ok && w.length >= best.cost())) return;      // (it cannot be the better one)
        for (size_t i = 1; i < w.p.size(); ++i) if (!nav.raycast_walkable(w.p[i - 1], w.p[i])) return;
        measure(w, threat_eye, nav, best.ok ? best.cost() : 1e9f);
        w.ok = true;
        if (!best.ok || w.cost() < best.cost()) best = std::move(w);
    };
    try_way({ from, to });
    if (straight < 5.0f || (best.ok && best.open < 2.0f)) return best;      // (short, or hidden all the way)
    const glm::vec2 d = glm::vec2(to.x - from.x, to.z - from.z) / std::max(straight, 1e-3f);
    const auto at = [&](float u, float side) { glm::vec3 p(from.x + d.x * straight * u - d.y * side, from.y, from.z + d.y * straight * u + d.x * side); p.y = ground(p.x, p.z); return p; };
    for (const float side : { 4.5f, -4.5f, 9.0f, -9.0f, 15.0f, -15.0f }) {
        if (std::abs(side) > 0.75f * straight) break;
        try_way({ from, at(0.5f, side), to });
        if (straight > 14.0f) try_way({ from, at(0.22f, side), at(0.78f, side), to });
    }
    if (best.ok && best.length > kAside * straight && best.open > 0.8f * best.length) best.ok = false;      // (a long way round that hides nothing: the navigation knows a shorter one)
    return best;
}

// ---------------------------------------------------------------------------------------------- the hiding places
struct SearchBoard {
    struct Place { glm::vec3 at{0.0f}; glm::vec3 cover{0.0f}; float worth = 0.0f; int by = -1; double until = 0.0; bool clear = false; int failed = -1; };      // (`until`: by then he should have been there; `failed`: who could not get there)
    std::vector<Place> places;
    glm::vec3 last{1e9f}, heading{0.0f};      // where he was last seen; the way he went there (unit, or 0)
    double began = 0.0;
    float  looked = 0.0f;                     // m round `last` from which the places were taken
    static constexpr float kFirst = 16.0f, kRuns = 3.5f, kRunsS = 5.0f, kGrow = 1.3f, kMost = 60.0f;      // m; m/s while he runs, and for how long; m/s; m
    static constexpr float kThere = 1.6f, kSeesIn = 9.0f;                    // m: he stands there; he sees from here that nobody is there
    static constexpr size_t kPlaces = 40;
    static constexpr int    kAsk = 48;        // ... and so many lines of sight at the most for one growing of the list

    // How far he can be by now.
    float reach(double now) const { return std::min(kFirst + kRuns * std::min(float(now - began), kRunsS) + kGrow * std::max(float(now - began) - kRunsS, 0.0f), kMost); }
    // A new trail (he was seen somewhere else): the list begins again.
    void trail(glm::vec3 at, glm::vec3 moving, double now) {
        last = at; began = now; looked = 0.0f; places.clear();
        const float l = glm::length(glm::vec2(moving.x, moving.z));
        heading = l > 0.6f ? glm::vec3(moving.x / l, 0.0f, moving.z / l) : glm::vec3(0.0f);
    }
    bool wants_places(double now) const { return looked + 8.0f < reach(now) || looked == 0.0f; }
    // More places, from the navigation's covers round `last` out to `radius`. `hidden(p)`: none of the searchers sees it from where he is.
    template <class Hidden>
    void add(const std::vector<CoverPoint>& found, float radius, Hidden&& hidden) {
        std::vector<Place> likely;
        for (const CoverPoint& c : found) {
            const float d = flat_dist(c.pos, last);
            if (d > radius || d < looked * 0.75f) continue;
            Place p; p.at = c.pos; p.cover = c.normal;
            const glm::vec2 to(c.pos.x - last.x, c.pos.z - last.z);
            const float ahead = d > 1.0f ? (to.x * heading.x + to.y * heading.z) / d : 0.0f;
            p.worth = 12.0f * ahead - 0.45f * d + (c.low ? 0.0f : 2.0f);               // (the way he ran; near; a wall hides more than a car)
            likely.push_back(p);
        }
        std::sort(likely.begin(), likely.end(), [](const Place& a, const Place& b) { return a.worth > b.worth; });
        int asked = 0;
        for (const Place& p : likely) {
            if (places.size() >= kPlaces || asked >= kAsk) break;
            bool have = false;
            for (const Place& q : places) have |= flat_dist(q.at, p.at) < 3.0f;      // (one look sees both)
            if (!have && (++asked, hidden(p.at))) places.push_back(p);
        }
        looked = std::max(looked, radius);
    }
    // Everybody, each tick: what he sees from where he stands is off the list. `sees(eye, p)`: a clear line.
    template <class Sees>
    void look(int id, glm::vec3 me, glm::vec3 facing, Sees&& sees) {
        const glm::vec3 eye = me + glm::vec3(0.0f, 1.6f, 0.0f);
        for (Place& p : places) {
            if (p.clear) continue;
            const float d = flat_dist(me, p.at);
            if (d > kSeesIn) continue;
            const glm::vec2 to(p.at.x - me.x, p.at.z - me.z);
            const bool front = d < kThere || to.x * facing.x + to.y * facing.z > 0.3f * d;
            if (d < kThere || (front && sees(eye, p.at + glm::vec3(0.0f, 0.7f, 0.0f)))) { p.clear = true; if (p.by == id) p.by = -1; }
        }
    }
    // The next place for him: his own until it is clear; else the best that nobody has, near him before far. -1: none is left.
    int next(int id, glm::vec3 me, double now) {
        int best = -1; float bs = -1e9f;
        for (size_t i = 0; i < places.size(); ++i) {
            Place& p = places[i];
            if (p.by == id && !p.clear && now < p.until) return int(i);
            if (p.by == id) { if (now >= p.until) give_up(id); p.by = -1; }
        }
        for (size_t i = 0; i < places.size(); ++i) {
            const Place& p = places[i];
            if (p.clear || (p.by >= 0 && now < p.until + 6.0)) continue;
            if (p.failed == id) continue;
            const float s = p.worth - 0.35f * flat_dist(me, p.at);
            if (s > bs) { bs = s; best = int(i); }
        }
        if (best >= 0) { places[size_t(best)].by = id; places[size_t(best)].until = now + 9.0 + double(flat_dist(me, places[size_t(best)].at)) / 1.1; }      // (at a careful walk, and not straight)
        return best;
    }
    // He has looked: his place is off the list.
    void done(int id) { for (Place& p : places) if (p.by == id) { p.by = -1; p.clear = true; } }
    // He cannot get there: another tries it, once.
    void give_up(int id) { for (Place& p : places) if (p.by == id) { p.by = -1; p.clear = p.failed >= 0; p.failed = id; } }
    int open() const { int n = 0; for (const Place& p : places) n += !p.clear; return n; }
};

// From where he looks at a place: not into it, but a step to its open side, so that he comes round the corner with the gun up. What
// hides it (p.cover: the way to it) is never between: then from beside it, on the side he comes from.
inline glm::vec3 look_from(const SearchBoard::Place& p, glm::vec3 me) {
    glm::vec2 d(me.x - p.at.x, me.z - p.at.z);
    const float l = glm::length(d);
    if (l < 1.3f) return p.at;
    d /= l;
    const glm::vec2 n(p.cover.x, p.cover.z);
    if (const float in = glm::dot(d, n); in > -0.2f && glm::dot(n, n) > 0.5f) {
        d -= n * in;
        const float s = glm::length(d);
        d = s > 0.05f ? d / s : glm::vec2(-n.y, n.x);
        d = glm::normalize(d - 0.35f * n);
    }
    return p.at + glm::vec3(d.x, 0.0f, d.y) * 1.2f;
}

// ---------------------------------------------------------------------------------------------- who does what
enum class Part : uint8_t { Press, Left, Right, Watch, Back };      // closer from cover to cover; round its left / right; stays and keeps his gun there; away, behind something
inline const char* part_name(Part p) { static const char* const n[] = { "press", "left", "right", "watch", "back" }; return n[size_t(p)]; }

struct Fighter { int id = 0; glm::vec3 pos{0.0f}; bool sees = false; float hurt = 0.0f; Part part = Part::Press; };      // hurt: 0 whole .. 1

constexpr float kAngleWon = 0.96f;         // rad (55 degrees): this far round from the others he is at the target's side
constexpr float kHurtBack = 0.45f;         // hurt more than this and alone: back

// How far round the target he stands from where most of the others are (rad, signed: + its right as they see it).
inline float angle_round(glm::vec3 me, glm::vec3 target, glm::vec3 others) {
    const glm::vec2 a(others.x - target.x, others.z - target.z), b(me.x - target.x, me.z - target.z);
    return std::atan2(a.x * b.y - a.y * b.x, glm::dot(a, b));
}

// Each one's part, from all of them at once (five times a second). A part once given is kept while it makes sense: nobody turns on his heel.
inline void part_of(std::vector<Fighter>& f, glm::vec3 target) {
    const size_t n = f.size();
    if (!n) return;
    for (Fighter& x : f) if (x.part == Part::Back && (x.hurt < kHurtBack || n > 2)) x.part = Part::Press;
    if (n == 1) { f[0].part = f[0].hurt > kHurtBack ? Part::Back : Part::Press; return; }
    glm::vec3 mid(0.0f);
    for (const Fighter& x : f) mid += x.pos / float(n);
    const int sides = n >= 4 ? 2 : n >= 3 ? 1 : 0, watch = n >= 3 ? 1 : 0;
    int left = 0, right = 0, eyes = 0;
    for (Fighter& x : f) {
        if (x.hurt > kHurtBack && (x.part == Part::Left || x.part == Part::Right)) x.part = Part::Press;      // (who is hurt does not run round)
        if (x.part == Part::Left) { if (left || !sides) x.part = Part::Press; else ++left; }
        if (x.part == Part::Right) { if (right || left + right >= sides) x.part = Part::Press; else ++right; }
        if (x.part == Part::Watch) { if (eyes >= watch || !x.sees) x.part = Part::Press; else ++eyes; }
    }
    // (the one who is furthest round that way already goes that way; the one with the clearest view, and farthest off, watches)
    const auto give = [&](Part p) {
        Fighter* best = nullptr; float bs = -1e9f;
        for (Fighter& x : f) {
            if (x.part != Part::Press || (p != Part::Watch && x.hurt > kHurtBack) || (p == Part::Watch && !x.sees)) continue;
            const float a = angle_round(x.pos, target, mid);
            const float s = p == Part::Watch ? flat_dist(x.pos, target) + 30.0f * x.hurt : p == Part::Left ? -a : a;
            if (s > bs) { bs = s; best = &x; }
        }
        if (best) best->part = p;
        return best != nullptr;
    };
    if (watch && !eyes && n - size_t(left + right) > 1) give(Part::Watch);
    if (sides >= 1 && !left && !(sides == 1 && right)) left += give(Part::Left);
    if (sides >= 2 && !right) right += give(Part::Right);
}

}  // namespace vibe::npc::combat
