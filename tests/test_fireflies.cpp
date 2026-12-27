// The fireflies (engine/fireflies.h).
#include <catch2/catch_test_macros.hpp>
#include "engine/fireflies.h"
#include <cmath>
using namespace vibe;

TEST_CASE("Fireflies: in the woods and by the water, on warm dry nights", "[outdoor][fireflies]") {
    using namespace fireflies;
    float wood = 0, bank = 0, field = 0, high = 0;
    for (int x = 0; x < 60; ++x) for (int z = 0; z < 60; ++z) {
        const float X = 9.0f * float(x), Z = 9.0f * float(z);
        wood += living(X, Z, 1.0f, 1e9f, 40, 0.97f); bank += living(X, Z, 0.0f, 12, 10, 0.97f); field += living(X, Z, 0.0f, 1e9f, 40, 0.97f); high += living(X, Z, 1.0f, 1e9f, 300, 0.97f);
        CHECK(living(X, Z, 1.0f, 0.0f, 0.2f, 1.0f) == 0.0f);      // the water itself
    }
    CHECK(wood / 3600 > 0.25f); CHECK(bank / 3600 > 0.3f); CHECK(field == 0.0f); CHECK(high == 0.0f);
    CHECK(out(22, 1, 1, 0, 0, 2) == 1.0f); CHECK(out(4, 1, 1, 0, 0, 2) < 0.4f); CHECK(out(13, 0, 1, 0, 0, 2) == 0.0f);
    CHECK(out(22, 1, 0, 0, 0, 2) == 0.0f); CHECK(out(22, 1, 1, 0.5f, 0, 2) == 0.0f); CHECK(out(22, 1, 1, 0, 0.5f, 2) == 0.0f);
}
TEST_CASE("Fireflies: each on its own clock, near its square, never in the ground", "[outdoor][fireflies]") {
    using namespace fireflies;
    int lit = 0, squares = 0;
    for (int x = -20; x < 20; ++x) for (int z = -20; z < 20; ++z) {
        ++squares; int last = flash(x, z, 100.0f), n = 0;
        for (float t = 100.0f; t < 160.0f; t += 1.0f / 60.0f) {
            const int k = flash(x, z, t); CHECK((k == last || k == last + 1));
            if (k != last) {
                ++n; const Glow g = glow(x, z, k, 1.0f);
                if (g.lit) {
                    ++lit; const glm::vec2 mid = (glm::vec2(float(x), float(z)) + 0.5f) * kCell;
                    CHECK(glm::distance(g.at, mid) < 3.1f); CHECK(g.over > 0.3f); CHECK(g.over < 2.5f); CHECK(glm::length(g.vel) < 0.6f);
                }
            }
            last = k;
        }
        CHECK(n >= 10); CHECK(n <= 18); CHECK_FALSE(glow(x, z, last, 0.0f).lit);
    }
    CHECK(float(lit) * kGlow / 60.0f / float(squares) < 0.35f);      // never all at once
}
