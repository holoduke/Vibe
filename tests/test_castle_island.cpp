// The castle's island (engine/castle_island.h): whole under the castle, not square, back to the land's own height at its edge.
#include "engine/castle_island.h"

#include <catch2/catch_test_macros.hpp>

using namespace vibe;

TEST_CASE("castle island: solid under every wall and tower, an uneven shore, the lake untouched", "[castle_island]") {
    const float bed = 17.0f, water = 20.9f;
    // (the corner towers stand at 11 m with a foot of 3.6 m; the walls reach 12.6 m)
    for (int k = 0; k < 720; ++k) {
        const float a = float(k) * 3.14159265f / 360.0f, c = std::cos(a), s = std::sin(a);
        for (float r = 12.0f; r < 19.2f; r += 0.4f)
            if (std::max(std::abs(c * r), std::abs(s * r)) > castle_island::kInside) CHECK(castle_island::ground(bed, c * r, s * r) > water + 0.35f);
        CHECK(castle_island::ground(bed, c * 50.0f, s * 50.0f) == bed);
    }
    CHECK(castle_island::ground(21.4f, 3.0f, 4.0f) == 21.4f);              // (the courtyard's sunk ground stays)
    CHECK(castle_island::ground(25.0f, 24.0f, 0.0f) >= 25.0f);             // (never lowers the land)
    // the shore: metres from the middle, by direction
    float lo = 1e9f, hi = 0.0f, worst = 0.0f, prev = -1.0f;
    for (int k = 0; k <= 360; ++k) {
        const float a = float(k) * 3.14159265f / 180.0f;
        float r = 15.0f;
        while (r < 50.0f && castle_island::ground(bed, std::cos(a) * r, std::sin(a) * r) > water) r += 0.05f;
        lo = std::min(lo, r); hi = std::max(hi, r);
        if (prev > 0.0f) worst = std::max(worst, std::abs(r - prev));
        prev = r;
    }
    CHECK(lo > 19.5f); CHECK(hi < 32.0f); CHECK(hi - lo > 4.0f);           // (uneven: over 4 m between its narrowest and its widest)
    CHECK(worst < 0.8f);                                                    // (and smooth: no corner)
}
