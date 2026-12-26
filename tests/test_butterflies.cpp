// The butterflies and bumblebees (engine/butterflies.h).
#include <catch2/catch_test_macros.hpp>
#include "engine/butterflies.h"
using namespace vibe;

TEST_CASE("Butterflies: few, near their flowers, never through the ground, slow", "[outdoor][butterflies]") {
    using namespace butterflies;
    int n = 0, bare = 0, kind[kSpecies] = {}; float sat = 0, all = 0;
    for (int x = -20; x < 20; ++x) for (int z = -20; z < 20; ++z) {
        bare += of(x, z, 0.0f).there; const One o = of(x, z, 1.0f); if (!o.there) continue;
        ++n; ++kind[o.species];
        for (float t = 0; t < 120; t += 1.37f) {
            const Pose p = pose(o, t), q = pose(o, t + 0.05f);
            CHECK(p.at.y > 0.05f); CHECK(p.at.y < 1.4f); CHECK(glm::distance(vec2(p.at.x, p.at.z), o.home) < 4.0f); CHECK(glm::distance(p.at, q.at) / 0.05f < 4.5f); CHECK(std::abs(p.wing) < 1.5f);
            if (o.species < 3) { sat += p.rest; all += 1; }
        }
    }
    CHECK(bare == 0); CHECK(n > 800); CHECK(n < 1200); for (int k : kind) CHECK(k > 100);
    CHECK(sat / all > 0.15f); CHECK(sat / all < 0.5f);
    CHECK(size(3) == 1.0f); CHECK(size(kReach) == 0.0f); CHECK(busy(13, 2.8f, 0, 0, 0) > 0.9f); CHECK(busy(13, 2.8f, 0.5f, 0, 0) == 0.0f); CHECK(busy(22, 2.8f, 0, 0, 1) == 0.0f);
}
