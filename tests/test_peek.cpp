// The player's lean past a corner and his rise over a car (game/peek.h).
#include <catch2/catch_test_macros.hpp>

#include "game/peek.h"

#include <vector>

using namespace vibe::game;

namespace {
struct Box { glm::vec3 lo, hi; };
// (he looks along -z from 0, 0, 0 at a point straight ahead; x his right, y up from the eye)
struct World {
    std::vector<Box> boxes;
    float dist = 30.0f;
    float ray(glm::vec3 o, glm::vec3 d, float len) const {
        float best = len;
        for (const Box& b : boxes) {
            float t0 = 0.0f, t1 = best; bool hit = true;
            for (int i = 0; i < 3 && hit; ++i) {
                if (std::abs(d[i]) < 1e-8f) { hit = o[i] >= b.lo[i] && o[i] <= b.hi[i]; continue; }
                float a = (b.lo[i] - o[i]) / d[i], c = (b.hi[i] - o[i]) / d[i];
                if (a > c) std::swap(a, c);
                t0 = std::max(t0, a); t1 = std::min(t1, c); hit = t0 <= t1;
            }
            if (hit) best = std::min(best, t0);
        }
        return best;
    }
    peek::Want choose(bool fp, bool crouched) const {
        const glm::vec3 at(0.0f, 0.0f, -dist);
        peek::Ask q; q.first_person = fp; q.crouched = crouched; q.dist = dist;
        return peek::choose(q, [&](float s, float u) {
            const glm::vec3 o(s, u, 0.0f), d = fp ? glm::vec3(0.0f, 0.0f, -dist) : at - o;
            return ray(o, glm::normalize(d), glm::length(d));
        }, [&](float s) { return ray(glm::vec3(0.0f), glm::vec3(s > 0.0f ? 1.0f : -1.0f, 0.0f, 0.0f), 0.6f); });
    }
};
const Box kWallLeft{ { -5.0f, -2.0f, -1.2f }, { 0.12f, 3.0f, -0.6f } };       // a wall before him that ends 12 cm to his right
const Box kCar{ { -2.3f, -1.1f, -2.4f }, { 2.3f, 0.02f, -0.7f } };            // a bonnet 2 cm over his crouched eye
}

TEST_CASE("the player leans out past a corner when he aims, no further than it takes", "[peek]") {
    for (const bool fp : { false, true }) {
        World w; w.boxes = { kWallLeft };
        const peek::Want out = w.choose(fp, false);
        CHECK(out.side > 0.12f); CHECK(out.side < 0.24f); CHECK(out.rise == 0.0f);
        // the same wall from its other side
        w.boxes = { { { -0.12f, -2.0f, -1.2f }, { 5.0f, 3.0f, -0.6f } } };
        const peek::Want left = w.choose(fp, false);
        CHECK(left.side < -0.12f); CHECK(left.side > -0.24f);
        // the middle of a wall: nothing to lean past
        w.boxes = { { { -5.0f, -2.0f, -1.2f }, { 5.0f, 3.0f, -0.6f } } };
        CHECK(w.choose(fp, true).side == 0.0f); CHECK(w.choose(fp, true).rise == 0.0f);
        // nothing before him
        w.boxes.clear();
        CHECK(w.choose(fp, true).side == 0.0f); CHECK(w.choose(fp, true).rise == 0.0f);
        // something beside him where his shoulder would go
        w.boxes = { kWallLeft, { { 0.2f, -2.0f, -0.4f }, { 1.0f, 2.0f, 0.5f } } };
        CHECK(w.choose(fp, false).side == 0.0f);
    }
}

TEST_CASE("crouched behind a car he comes up over it, just far enough; standing he does not", "[peek]") {
    for (const bool fp : { false, true }) {
        World w; w.boxes = { kCar };
        const peek::Want up = w.choose(fp, true);
        CHECK(up.side == 0.0f); CHECK(up.rise * 0.66f > 0.05f); CHECK(up.rise * 0.66f < 0.20f);
        CHECK(w.choose(fp, false).rise == 0.0f);
        // at its corner: round it, lower than over it
        w.boxes = { { { -2.3f, -1.1f, -2.4f }, { 0.10f, 0.30f, -0.7f } } };
        const peek::Want round = w.choose(fp, true);
        CHECK(round.side > 0.10f); CHECK(round.rise == 0.0f);
    }
}

TEST_CASE("what he aims at is not in his own way", "[peek]") {
    World w; w.dist = 1.5f;      // somebody, a door, a box right before him: the crosshair is on it
    w.boxes = { { { -0.3f, -1.0f, -1.9f }, { 0.3f, 0.5f, -1.5f } } };
    CHECK(w.choose(false, true).side == 0.0f); CHECK(w.choose(false, true).rise == 0.0f);
    // in his own view: a bottle at arm's length
    w.dist = 30.0f; w.boxes = { { { -0.04f, -0.3f, -0.9f }, { 0.04f, 0.04f, -0.8f } } };
    CHECK(w.choose(true, true).side == 0.0f); CHECK(w.choose(true, true).rise == 0.0f);
    // ... and a wall he stands two metres from
    w.boxes = { { { -5.0f, -2.0f, -2.4f }, { 0.12f, 3.0f, -2.0f } } };
    CHECK(w.choose(true, false).side == 0.0f);
}

TEST_CASE("out in a quarter of a second, back when he lowers the gun, never past the place", "[peek]") {
    peek::State s;
    const peek::Want out{ 0.25f, 0.0f };
    float most = 0.0f, fastest = 0.0f, last = 0.0f;
    for (int i = 0; i < 60; ++i) { s.step(out, 1.0f / 60.0f); most = std::max(most, s.side); fastest = std::max(fastest, (s.side - last) * 60.0f); last = s.side; if (i == 27) CHECK(s.side > 0.22f); }
    CHECK(most < 0.2501f); CHECK(fastest < 1.6f);
    for (int i = 0; i < 90; ++i) s.step({}, 1.0f / 60.0f);
    CHECK(s.side == 0.0f);
    // a post he walks past while he aims: a tenth of a second does nothing
    for (int i = 0; i < 5; ++i) s.step(out, 1.0f / 60.0f);
    for (int i = 0; i < 30; ++i) { s.step({}, 1.0f / 60.0f); CHECK(s.side == 0.0f); }
    CHECK(peek::drop_of(0.32f) < 0.10f);
}
