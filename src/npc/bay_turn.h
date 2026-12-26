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
constexpr float kRadius = 3.6f;          // m: no curve tighter than this (a car park's crawl)

constexpr float kArc = 1.17f;            // the ends' pull at which the curve is a quarter circle (to a centimetre)
// off: metres along the aisle between the curve's end there and the bay; straight: its last metres, along the bay; pull: how
// long its ends' tangents are against the distance between them (1: the usual curve, tighter in its middle than a circle).
struct Turn { float off = 6.0f, straight = 0.0f, pull = 1.0f; float room = 1e9f; };

// The way from a (on the aisle, going ta) to b (the bay's middle, nose tb), a point about every half metre.
inline std::vector<glm::vec3> way(glm::vec3 a, glm::vec2 ta, glm::vec3 b, glm::vec2 tb, const Turn& w) {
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
inline float room(const std::vector<glm::vec3>& w, float hl, float hw, const std::vector<VBox>& beside, float enough = 1e9f, float radius = 0.0f, float floor = -1e9f) {
    float r = enough;
    glm::vec2 last(0.0f);
    for (size_t i = 1; i < w.size(); ++i) {
        const glm::vec2 d(w[i].x - w[i - 1].x, w[i].z - w[i - 1].z);
        const float l = glm::length(d);
        if (l < 1e-3f) continue;
        const glm::vec2 t = d / l;
        if (i > 1 && radius > 0.0f && std::acos(std::clamp(glm::dot(t, last), -1.0f, 1.0f)) > l / radius) return -1.0f;
        last = t;
        const VBox me = vs_box(0, 0.5f * (w[i] + w[i - 1]), std::atan2(t.x, -t.y), hl, hw);
        for (const VBox& o : beside) r = std::min(r, vs_gap(me, o));
        if (r <= floor) return r;
    }
    return r;
}

// The turn for a bay (its middle b, nose tb): the usual one (`usual` metres before it) while that keeps the room there is,
// else the best of a few, if that keeps kLeast (in a car park too tight for either the usual one stays: a car takes a bay
// with nobody beside it there while there is one). at(off, p, t): the aisle's point `off` metres before the bay and its direction; false: not there.
template <class At>
Turn choose(At&& at, float usual, glm::vec3 b, glm::vec2 tb, float hl, float hw, const std::vector<VBox>& beside) {
    Turn best{ usual, 0.0f, 1.0f, 1e9f };
    // (what the parked cars leave each other is the most there is)
    const VBox here = vs_box(0, b, std::atan2(tb.x, -tb.y), hl, hw);
    float most = kRoom;
    for (const VBox& o : beside) most = std::min(most, vs_gap(here, o));
    glm::vec3 p; glm::vec2 t;
    best.room = at(usual, p, t) ? room(way(p, t, b, tb, best), hl, hw, beside, most) : -1.0f;
    if (best.room >= most - 0.01f) return best;
    const Turn plain = best;
    for (const float off : { 4.4f, 4.8f, 5.2f, 4.0f, 5.6f, 6.0f, 6.8f }) {
        if (!at(off, p, t)) continue;
        for (const float st : { 0.0f, 0.4f, 0.8f, 1.2f, 1.6f, 2.4f }) {
            Turn w{ off, st, kArc };
            w.room = room(way(p, t, b, tb, w), hl, hw, beside, most, kRadius, best.room + 0.02f);
            if (w.room > best.room + 0.02f) best = w;
            if (best.room >= most - 0.01f) return best;
        }
    }
    return best.room >= kLeast ? best : plain;
}

} // namespace vibe::npc::bay_turn
