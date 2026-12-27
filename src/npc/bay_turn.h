#pragma once
// THE TURN INTO A BAY AND OUT OF IT (2026-12-26). A car's way from its aisle into a bay was one curve that began 6 m
// before the bay, whatever stood beside it. Where the aisle runs close to the row (the race circuit's: 4.75 m from its
// line to the bays' middles) that curve took the car's corner through the car parked in the bay before: the guard
// stopped it there, and it stood for good - the same five cars in every rush hour.
//
// So the curve is CHOSEN, once per bay when the car park is set up: the usual one where it keeps kRoom clear of a car on
// either side, else the one of a few (it begins later or earlier, ends with a straight piece) that keeps the most.
// A car's outline is taken as a box whose middle runs along the way, as the commuters' cars far from a player are moved.
#include <glm/glm.hpp>
#include <algorithm>
#include <cmath>
#include <vector>
#include "npc/vehicle_space.h"

namespace vibe::npc::bay_turn {

constexpr float kRoom = 0.30f;           // m: this much room beside a parked car and the usual curve stays
constexpr float kLeast = 0.10f;          // m: another curve is taken only if it keeps this much
constexpr float kSnug = 0.20f;           // m: less than this on the usual curves, and swinging out to the far side of the aisle first is tried
constexpr float kRadius = 3.6f;          // m: no curve tighter than this (a car park's crawl)

constexpr float kSteered = 4.0f;         // m: the tightest circle a car steers

constexpr float kArc = 1.17f;            // the ends' pull at which the curve is a quarter circle (to a centimetre)
// off: metres along the aisle between the curve's end there and the bay; straight: its last metres, along the bay; pull: how
// long its ends' tangents are against the distance between them (1: the usual curve, tighter in its middle than a circle).
// swing > 0 (2026-12-27): as a driver does between two parked cars - over `lead` metres out to the far side of the aisle by
// `swing`, a quarter circle of radius off - lead, and straight in.
struct Turn { float off = 6.0f, straight = 0.0f, pull = 1.0f; float room = 1e9f; float swing = 0.0f, lead = 0.0f; };

// The way from a (on the aisle, going ta) to b (the bay's middle, nose tb), a point about every half metre.
inline std::vector<glm::vec3> way(glm::vec3 a, glm::vec2 ta, glm::vec3 b, glm::vec2 tb, const Turn& w) {
    if (w.swing > 0.0f) {
        // (x along the aisle from a, y from the aisle's line to the bay's side; the bay lies at (off, D))
        glm::vec2 ny(-ta.y, ta.x); const glm::vec2 to(b.x - a.x, b.z - a.z);
        if (glm::dot(to, ny) < 0.0f) ny = -ny;
        const float X = glm::dot(to, ta), D = glm::dot(to, ny), R = w.off - w.lead, lead = std::max(X - R, 0.5f);
        std::vector<glm::vec3> out;
        auto put = [&](float x, float y) { const glm::vec2 q = glm::vec2(a.x, a.z) + ta * x + ny * y; out.push_back({ q.x, glm::mix(a.y, b.y, std::clamp(y / std::max(D, 0.1f), 0.0f, 1.0f)), q.y }); };
        const int n0 = std::max(3, int(lead / 0.5f)), n1 = std::max(6, int(R * 1.5708f / 0.5f));
        for (int i = 0; i <= n0; ++i) { const float x = float(i) / float(n0); put(lead * x, -w.swing * x * x * (3.0f - 2.0f * x)); }
        for (int i = 1; i <= n1; ++i) { const float g = 1.5707963f * float(i) / float(n1); put(lead + R * std::sin(g), -w.swing + R * (1.0f - std::cos(g))); }
        const float y0 = R - w.swing;
        const int n2 = std::max(1, int((D - y0) / 0.5f));
        for (int i = 1; i < n2; ++i) put(X, y0 + (D - y0) * float(i) / float(n2));
        out.push_back(b);
        return out;
    }
    const float straight = w.straight;
    const glm::vec2 A(a.x, a.z), B = glm::vec2(b.x, b.z) - tb * straight;
    const float len = std::max(glm::distance(A, B), 0.5f);
    const glm::vec2 m0 = ta * (len * w.pull), m1 = tb * (len * w.pull);
    const int n = std::max(3, int(len * 1.2f / 0.5f)), ns = straight > 0.0f ? std::max(1, int(straight / 0.5f)) : 0;
    std::vector<glm::vec3> out; out.reserve(size_t(n + ns + 1));
    for (int i = 0; i <= n; ++i) {
        const float x = float(i) / float(n), x2 = x * x, x3 = x2 * x;
        const glm::vec2 q = (2.0f * x3 - 3.0f * x2 + 1.0f) * A + (x3 - 2.0f * x2 + x) * m0 + (3.0f * x2 - 2.0f * x3) * B + (x3 - x2) * m1;
        out.push_back({ q.x, glm::mix(a.y, b.y, x2 * (3.0f - 2.0f * x)), q.y });
    }
    for (int i = 1; i <= ns; ++i) { const glm::vec2 q = B + tb * (straight * float(i) / float(ns)); out.push_back({ q.x, b.y, q.y }); }
    return out;
}

// The least room a car (half its length and width hl, hw) keeps to the outlines `beside` along the way, `enough` at most; -1:
// a bend tighter than `radius`. It stops as soon as there is no more than `floor`.
// ahead: metres the body's middle is before the point that runs along the way (half a wheelbase: a steered car's rear axle does).
inline float room(const std::vector<glm::vec3>& w, float hl, float hw, const std::vector<VBox>& beside, float enough = 1e9f, float radius = 0.0f, float floor = -1e9f, float ahead = 0.0f) {
    float r = enough;
    glm::vec2 last(0.0f);
    for (size_t i = 1; i < w.size(); ++i) {
        const glm::vec2 d(w[i].x - w[i - 1].x, w[i].z - w[i - 1].z);
        const float l = glm::length(d);
        if (l < 1e-3f) continue;
        const glm::vec2 t = d / l;
        if (i > 1 && radius > 0.0f && std::acos(std::clamp(glm::dot(t, last), -1.0f, 1.0f)) > l / radius) return -1.0f;
        last = t;
        const glm::vec3 mid = 0.5f * (w[i] + w[i - 1]) + glm::vec3(t.x, 0.0f, t.y) * ahead;
        if (ahead > 0.0f && (mid.x - w.back().x) * t.x + (mid.z - w.back().z) * t.y > 0.0f) break;      // (its middle has come to the end)
        const VBox me = vs_box(0, mid, std::atan2(t.x, -t.y), hl, hw);
        for (const VBox& o : beside) r = std::min(r, vs_room(me, o, 1.0f));
        if (r <= floor) return r;
    }
    return r;
}

// The turn for a bay (its middle b, nose tb): the usual one (`usual` metres before it) while that keeps the room there is,
// else the best of a few, if that keeps kLeast (in a car park too tight for either the usual one stays: a car takes a bay
// with nobody beside it there while there is one). at(off, p, t): the aisle's point `off` metres before the bay and its direction; false: not there.
// `next`: which of `beside` stands in the bay just past it (-1: none). A car STEERED into its bay - its rear wheels follow the
// line, its nose swings wide of it (`wheelbase`) - cannot come between two others in one go in bays of 2.5 m, but does while that
// one is empty: the turn keeps clear for both, a car on its line between two and a steered one with the next bay free.
template <class At>
Turn choose(At&& at, float usual, glm::vec3 b, glm::vec2 tb, float hl, float hw, const std::vector<VBox>& beside, int next = -1, float wheelbase = 2.7f) {
    std::vector<VBox> others = beside;
    if (next >= 0 && size_t(next) < others.size()) others.erase(others.begin() + next);
    const auto both = [&](const std::vector<glm::vec3>& w, float most, float radius, float floor) {
        const float r = room(w, hl, hw, beside, most, radius, floor);
        return r <= floor ? r : std::min(r, room(w, hl, hw, others, most, 0.0f, floor, 0.5f * wheelbase));
    };
    Turn best{ usual, 0.0f, 1.0f, 1e9f };
    // (what the parked cars leave each other is the most there is)
    const VBox here = vs_box(0, b, std::atan2(tb.x, -tb.y), hl, hw);
    float most = kRoom;
    for (const VBox& o : beside) most = std::min(most, vs_room(here, o, 1.0f));
    glm::vec3 p; glm::vec2 t;
    best.room = at(usual, p, t) ? both(way(p, t, b, tb, best), most, 0.0f, -1e9f) : -1.0f;
    if (best.room >= most - 0.01f) return best;
    const Turn plain = best;
    for (const float off : { 4.4f, 4.8f, 5.2f, 4.0f, 5.6f, 6.0f, 6.8f }) {
        if (!at(off, p, t)) continue;
        for (const float st : { 0.0f, 0.4f, 0.8f, 1.2f, 1.6f, 2.4f }) {
            Turn w{ off, st, kArc };
            w.room = both(way(p, t, b, tb, w), most, kRadius, best.room + 0.02f);
            if (w.room > best.room + 0.02f) best = w;
            if (best.room >= most - 0.01f) return best;
        }
    }
    // SWINGING OUT FIRST (2026-12-27): in a car park of 2.5 m bays no curve from the aisle's line keeps clear of a car on both
    // sides, so everybody took a bay with nobody beside it, and the car parks filled like a zebra. The shortest that will do.
    if (best.room < kSnug) {
        const glm::vec2 to(b.x, b.z);
        for (const float lead : { 4.0f, 4.8f, 5.6f }) {
            for (const float R : { 4.0f, 4.4f, 4.8f, 5.2f, 5.6f }) {
                if (!at(R + lead, p, t)) continue;
                const glm::vec2 d = to - glm::vec2(p.x, p.z);
                const float D = std::abs(t.x * d.y - t.y * d.x);
                for (const float swing : { 0.6f, 0.9f, 1.2f, 1.5f }) {
                    if (R - swing > D - 0.2f || 6.0f * swing * kSteered > lead * lead) continue;      // (as far out as a car can steer in that length)
                    Turn w{ R + lead, 0.0f, kArc, 1e9f, swing, lead };
                    w.room = both(way(p, t, b, tb, w), most, 0.0f, best.room + 0.02f);
                    if (w.room > best.room + 0.02f) best = w;
                }
            }
            if (best.room >= kSnug) break;
        }
    }
    return best.room >= kLeast ? best : plain;
}

} // namespace vibe::npc::bay_turn
