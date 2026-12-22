// The long range behind the volcano (engine/range.h, shaders/range.glsl, tools/range).
#include "engine/range.h"
#include "engine/globe.h"
#include "engine/terrain.h"

#include <catch2/catch_test_macros.hpp>
#include <algorithm>
#include <cmath>
#include <vector>

using namespace vibe;

TEST_CASE("The range runs over 100 km along the coast, nearly as tall as the volcano", "[range]") {
    REQUIRE(range::field().size() == size_t(range::width) * size_t(range::depth));
    float top = 0.0f; int high = 0, longest = 0, run = 0;
    for (int k = 1; k < 130; ++k) {                                  // a cut every kilometre
        const double z = double(range::north) + 1000.0 * k;
        float crest = 0.0f;
        for (double x = range::east; x > double(range::east) - 16384.0; x -= 64.0) crest = std::max(crest, range::height(x, z));
        top = std::max(top, crest);
        high += crest > 300.0f;
        run = crest > 200.0f ? run + 1 : 0; longest = std::max(longest, run);
    }
    CHECK(top > 700.0f); CHECK(top < 1000.0f);                       // (the volcano's rim: 1020 m)
    CHECK(longest >= 100); CHECK(high >= 90);
}

TEST_CASE("The range ends in the plain without a step and leaves the played land alone", "[range]") {
    for (double z = -64000.0; z <= 64000.0; z += 500.0) {
        CHECK(range::height(-5650.0, z) < 3.0f);
        CHECK(range::height(double(range::east) - 16384.0 + 60.0, z) < 3.0f);
        CHECK(range::height(-5000.0, z) == 0.0f);
        CHECK(range::height(0.0, z) == 0.0f);
    }
    for (double x = -21900.0; x < -5600.0; x += 200.0) { CHECK(range::height(x, -65480.0) < 3.0f); CHECK(range::height(x, 65480.0) < 3.0f); }
}

TEST_CASE("Its slope has no facets and the ground carries it", "[range][terrain]") {
    // between two samples the slope moves as little as from one centimetre to the next
    double worst = 0.0; float prev = 0.0f; bool have = false;
    for (double x = -13000.0; x > -13400.0; x -= 1.0) {
        const float s = (range::height(x - 0.5, 1500.0) - range::height(x + 0.5, 1500.0));
        if (have) worst = std::max(worst, double(std::abs(s - prev)));
        prev = s; have = true;
    }
    CHECK(worst < 0.12);
    if (globe::current().home) {
        for (double z : { -30000.0, -9000.0, 0.0, 12000.0, 31000.0 }) {
            double x = -12000.0; float best = 0.0f;
            for (double q = -8000.0; q > -20000.0; q -= 50.0) if (range::height(q, z) > best) { best = range::height(q, z); x = q; }
            const float g = world_ground_height(float(x), float(z), 20.9f, 9);
            CHECK(g > best - 30.0f); CHECK(g < best + 240.0f);
        }
    }
}
