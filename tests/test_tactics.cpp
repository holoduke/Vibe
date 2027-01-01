// How the armed people think ahead (src/npc/tactics.h): the way that is seen least, hiding places searched together, each his part.
#include <catch2/catch_test_macros.hpp>

#include <cmath>
#include <vector>

#include "npc/combat_ai.h"
#include "npc/tactics.h"

using namespace vibe::npc;
using namespace vibe::npc::combat;

namespace {
struct Box { glm::vec2 lo, hi; float top = 2.0f; };
// A flat square with boxes on it.
struct Yard final : NavQuery {
    std::vector<Box> b;
    int lines = 0;
    bool cut(glm::vec3 p, glm::vec3 q, float grow) const {
        for (const Box& x : b) {
            float t0 = 0.0f, t1 = 1.0f; const glm::vec2 o(p.x, p.z), d(q.x - p.x, q.z - p.z);
            bool miss = false;
            for (int k = 0; k < 2 && !miss; ++k) {
                const float lo = x.lo[k] - grow, hi = x.hi[k] + grow;
                if (std::abs(d[k]) < 1e-6f) { miss = o[k] < lo || o[k] > hi; continue; }
                float a = (lo - o[k]) / d[k], c = (hi - o[k]) / d[k]; if (a > c) std::swap(a, c);
                t0 = std::max(t0, a); t1 = std::min(t1, c); miss = t0 > t1;
            }
            if (!miss && std::min(p.y + (q.y - p.y) * t0, p.y + (q.y - p.y) * t1) < x.top) return true;
        }
        return false;
    }
    uint32_t request_path(glm::vec3, glm::vec3, float) override { return 1; }
    bool path_ready(uint32_t, std::vector<glm::vec3>&) override { return false; }
    bool raycast_walkable(glm::vec3 a, glm::vec3 c) override { return !cut(a, c, 0.3f); }
    bool line_clear(glm::vec3 a, glm::vec3 c) override { ++lines; return !cut(a, c, 0.0f); }
    void cover_candidates(glm::vec3, float, std::vector<CoverPoint>&) override {}
};
const auto flat_ground = [](float, float) { return 0.0f; };
glm::vec3 eye(float x, float z) { return { x, 1.6f, z }; }
CoverPoint cover(float x, float z) { CoverPoint c; c.pos = glm::vec3(x, 0.0f, z); return c; }
}  // namespace

TEST_CASE("he goes round behind what stands there, not across the open, when that is not much further", "[tactics][fight]") {
    Yard y; y.b = { { { -12.0f, 3.0f }, { 12.0f, 4.0f } } };      // a wall along the way; the target is on its far side
    const Way w = pick_way({ -14.0f, 0.0f, 2.0f }, { 14.0f, 0.0f, 2.0f }, eye(0.0f, 30.0f), y, flat_ground);
    REQUIRE(w.ok);
    REQUIRE(w.open < 5.0f);
    // the wall ten metres nearer him: the straight way is in the open, the way behind it is not
    Yard z; z.b = { { { -11.0f, -5.0f }, { 11.0f, -4.0f } } };
    const Way s = pick_way({ -14.0f, 0.0f, -4.5f }, { 14.0f, 0.0f, -4.5f }, eye(0.0f, 30.0f), z, flat_ground);
    REQUIRE(s.ok);                                                   // (straight through the wall is no way)
    REQUIRE(s.p.size() > 2);
    for (const glm::vec3& p : s.p) REQUIRE((p.z <= -4.5f || p.z == -4.5f));      // behind it, not before it
    REQUIRE(z.lines < 90);
    // nothing to hide behind: straight
    Yard none;
    REQUIRE(pick_way({ 0.0f, 0.0f, 0.0f }, { 20.0f, 0.0f, 0.0f }, eye(10.0f, 30.0f), none, flat_ground).p.size() == 2);
    // walled in: no way, the caller asks the navigation
    Yard in; in.b = { { { 5.0f, -60.0f }, { 6.0f, 60.0f } } };
    REQUIRE(!pick_way({ 0.0f, 0.0f, 0.0f }, { 20.0f, 0.0f, 0.0f }, eye(10.0f, 30.0f), in, flat_ground).ok);
}

TEST_CASE("a car hides who walks behind it bent over, not who stands beside it", "[tactics][fight]") {
    Block b; b.mid = glm::vec3(0.0f); b.yaw = 0.0f;                  // (it points along -z)
    REQUIRE(cut(b, eye(-20.0f, 0.0f), { 4.0f, 1.05f, 0.0f }, 0.0f));
    REQUIRE(!cut(b, eye(-20.0f, 5.0f), { 4.0f, 1.05f, 5.0f }, 0.0f));      // (past its tail)
    REQUIRE(!cut(b, { -20.0f, 1.6f, 0.0f }, { 4.0f, 1.6f, 0.0f }, 0.0f));   // (over its roof)
    REQUIRE(!cut(b, { -1.0f, 0.5f, 0.0f }, { -9.0f, 0.5f, 0.0f }, 0.3f));   // (he leaves from beside it)
    Yard y; std::vector<Block> cars(3, b); for (int k = 0; k < 3; ++k) { cars[size_t(k)].mid.x = -7.0f + 7.0f * float(k); cars[size_t(k)].yaw = 1.5708f; }
    WithBlocks q(y, cars);
    const Way w = pick_way({ -13.0f, 0.0f, -1.6f }, { 13.0f, 0.0f, -1.6f }, eye(0.0f, 25.0f), q, flat_ground);
    REQUIRE(w.ok);
    REQUIRE(w.open < 0.6f * w.length);                               // behind the row of them
}

TEST_CASE("they search the places that could hide him, each another one, the likely ones first", "[tactics][fight]") {
    SearchBoard b;
    b.trail({ 0.0f, 0.0f, 0.0f }, { 0.0f, 0.0f, 4.0f }, 0.0);
    REQUIRE(b.wants_places(0.0));
    b.add({ cover(0.0f, 10.0f), cover(0.0f, -10.0f), cover(6.0f, 2.0f), cover(6.5f, 3.0f), cover(40.0f, 0.0f) }, b.reach(0.0), [](glm::vec3) { return true; });
    REQUIRE(b.places.size() == 3);                                   // (two of them are one look; one is too far yet)
    const int first = b.next(1, { -5.0f, 0.0f, 0.0f }, 1.0), second = b.next(2, { -5.0f, 0.0f, 1.0f }, 1.0);
    REQUIRE(b.places[size_t(first)].at.z == 10.0f);                  // the way he ran
    REQUIRE(second != first);
    REQUIRE(b.next(1, { -5.0f, 0.0f, 0.0f }, 2.0) == first);         // his own until he has looked
    b.look(1, { 0.0f, 0.0f, 9.0f }, { 0.0f, 0.0f, 1.0f }, [](glm::vec3, glm::vec3) { return true; });
    REQUIRE(b.places[size_t(first)].clear);
    REQUIRE(b.next(1, { 0.0f, 0.0f, 9.0f }, 3.0) != first);
    REQUIRE(b.open() == 2);
    // a minute on he can be further away
    REQUIRE(b.wants_places(30.0));
    b.add({ cover(40.0f, 0.0f), cover(0.0f, 10.2f) }, b.reach(30.0), [](glm::vec3) { return true; });
    REQUIRE(b.places.size() == 4);
    REQUIRE(b.reach(2.0) == 23.0f);                                  // (he runs first, then he goes on more slowly)
    REQUIRE(b.reach(15.0) == 46.5f);
    // seen again elsewhere: a new list
    b.trail({ 100.0f, 0.0f, 0.0f }, glm::vec3(0.0f), 31.0);
    REQUIRE(b.places.empty());
}

// Three officers lost him. He sits behind one of the sheds of a yard and does not move: how long until one of them sees him?
namespace {
float found_after(glm::vec3 hides, bool together, uint32_t seed) {
    Yard y;
    for (const glm::vec2 c : { glm::vec2(-14.0f, 6.0f), glm::vec2(0.0f, 9.0f), glm::vec2(13.0f, 5.0f), glm::vec2(-8.0f, 20.0f), glm::vec2(7.0f, 21.0f), glm::vec2(20.0f, 18.0f) }) y.b.push_back({ c - glm::vec2(2.5f, 1.5f), c + glm::vec2(2.5f, 1.5f), 2.5f });
    std::vector<CoverPoint> spots;
    for (const Box& b : y.b)
        for (const glm::vec2 d : { glm::vec2(1, 0), glm::vec2(-1, 0), glm::vec2(0, 1), glm::vec2(0, -1) }) {
            const glm::vec2 m = 0.5f * (b.lo + b.hi), h = 0.5f * (b.hi - b.lo), p = m + d * (h + 0.6f);
            CoverPoint c; c.pos = glm::vec3(p.x, 0.0f, p.y); c.normal = glm::vec3(-d.x, 0.0f, -d.y); c.low = false; spots.push_back(c);
        }
    SearchBoard board; board.trail(glm::vec3(0.0f), glm::vec3(0.0f, 0.0f, 3.0f), 0.0);
    struct Man { Brain b; glm::vec3 p, f{0.0f, 0.0f, 1.0f}; float turn = 0.0f; } men[3];
    for (int i = 0; i < 3; ++i) { men[i].p = glm::vec3(-5.0f + 5.0f * float(i), 0.0f, -6.0f); men[i].b.rng = seed * 977u + uint32_t(i) * 7919u + 1u; men[i].b.st = State::Search; men[i].b.known = true; men[i].b.search_to = men[i].p; }
    const float dt = 0.05f;
    for (float t = 0.0f; t < 90.0f; t += dt) {
        if (together && board.wants_places(t)) board.add(spots, board.reach(t), [](glm::vec3) { return true; });
        for (int i = 0; i < 3; ++i) {
            Man& m = men[i];
            Sense s; s.hostile = true; s.me = m.p; s.target = hides; s.team.mates = 2;
            if (together) {
                board.look(i, m.p, m.f, [&](glm::vec3 a, glm::vec3 c) { return y.line_clear(a, c); });
                if (const int k = board.next(i, m.p, t); k >= 0) { s.look = true; s.look_at = look_from(board.places[size_t(k)], m.p); s.look_face = board.places[size_t(k)].at; }
            }
            if (m.b.st != State::Search) { m.b.st = State::Search; m.b.t = 0.0f; m.b.known = true; }
            const Order o = m.b.tick(s, dt);
            if (o.looked) board.done(i);
            glm::vec3 to = o.move ? o.go - m.p : o.face - m.p; to.y = 0.0f;
            const float l = glm::length(to);
            if (l > 0.01f) m.f = to / l;
            if (o.move && l > 0.05f) {      // (round a shed: the way the navigation would give)
                glm::vec3 go = m.f;
                if (y.raycast_walkable(m.p, m.p + go * std::min(l, 1.5f))) m.turn = 0.0f;
                else for (float a = 0.4f; a < 3.0f; a += 0.4f) {
                    bool ok = false;
                    for (float q : { a, -a }) {
                        if (m.turn * q < 0.0f) continue;      // (round it one way, not to and fro)
                        const glm::vec3 w(go.x * std::cos(q) - go.z * std::sin(q), 0.0f, go.x * std::sin(q) + go.z * std::cos(q));
                        if (y.raycast_walkable(m.p, m.p + w * 1.5f)) { go = w; m.turn = q; ok = true; break; }
                    }
                    if (ok) break;
                }
                m.p += go * std::min(o.speed * dt, l);
            }
            const glm::vec3 d = hides - m.p;
            if (glm::length(d) < 25.0f && glm::dot(d, m.f) > 0.34f * glm::length(d) && y.line_clear(m.p + glm::vec3(0.0f, 1.6f, 0.0f), hides + glm::vec3(0.0f, 0.9f, 0.0f))) return t;
        }
    }
    return 90.0f;
}
}  // namespace

TEST_CASE("who hides is found sooner when they look where one can hide", "[tactics][fight]") {
    float a = 0.0f, b = 0.0f, worst = 0.0f; int n = 0;
    for (const glm::vec3 h : { glm::vec3(0.0f, 0.0f, 11.3f), glm::vec3(-8.0f, 0.0f, 22.3f), glm::vec3(7.0f, 0.0f, 23.3f), glm::vec3(20.0f, 0.0f, 20.3f) })
        for (uint32_t s = 1; s <= 6; ++s, ++n) { const float t = found_after(h, true, s); a += t; worst = std::max(worst, t); b += found_after(h, false, s); }
    INFO("together " << a / float(n) << " s (worst " << worst << "), at random " << b / float(n) << " s");
    REQUIRE(a < 0.75f * b);
    REQUIRE(worst < 60.0f);
    CHECK(a / float(n) < 20.0f);
}

TEST_CASE("from three on one goes round, from four both ways, one watches; hurt and alone he falls back", "[tactics][fight]") {
    std::vector<Fighter> f = { { 1, { -4.0f, 0.0f, 0.0f }, true }, { 2, { 0.0f, 0.0f, -3.0f }, true }, { 3, { 4.0f, 0.0f, 0.0f }, true }, { 4, { 1.0f, 0.0f, 2.0f }, true } };
    const glm::vec3 target(0.0f, 0.0f, 30.0f);
    part_of(f, target);
    int n[5] = {}; for (const Fighter& x : f) ++n[int(x.part)];
    REQUIRE(n[int(Part::Left)] == 1);
    REQUIRE(n[int(Part::Right)] == 1);
    REQUIRE(n[int(Part::Watch)] == 1);
    REQUIRE(n[int(Part::Press)] == 1);
    const auto was = f;
    for (int k = 0; k < 20; ++k) part_of(f, target);
    for (size_t i = 0; i < f.size(); ++i) REQUIRE(f[i].part == was[i].part);      // (kept)
    // the one who goes round to one side is the one who is on that side already
    for (const Fighter& x : f) { if (x.part == Part::Left) REQUIRE(angle_round(x.pos, target, glm::vec3(0.0f)) < 0.0f); if (x.part == Part::Right) REQUIRE(angle_round(x.pos, target, glm::vec3(0.0f)) > 0.0f); }
    std::vector<Fighter> one = { { 1, glm::vec3(0.0f), true, 0.7f } };
    part_of(one, target);
    REQUIRE(one[0].part == Part::Back);
    one[0].hurt = 0.1f; part_of(one, target);
    REQUIRE(one[0].part == Part::Press);
    std::vector<Fighter> two = { { 1, glm::vec3(0.0f), true }, { 2, glm::vec3(2.0f, 0.0f, 0.0f), true } };
    part_of(two, target);
    for (const Fighter& x : two) REQUIRE(x.part == Part::Press);
}
