// The surf's waves (engine/surf_wave.h, the CPU twin of shaders/water_surf.glsl su_at): each wave has its own crest
// along the coast and its place in a set, so the fronts do not rise and break as one line along the whole beach
// (2026-12-08, the owner at the beach bar: "sometimes waves connect suddenly over a wide area. also the sides have a hard
// border").
#include "engine/surf_wave.h"

#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <cmath>
#include <vector>

using namespace vibe;

namespace {
// A straight beach along z at x = 2080 (the bay's waterline), a coast 600 m long.
constexpr float kX = 2080.0f, kZ0 = 2400.0f, kLen = 600.0f;

// The offsets are added to the clock. After slot 0 the next arrival is
// slot 3 of the following cycle, then 2, 1 and 0 again.
float crest(int m, float z) {
    return surf::wave(float((m + 3) / 4), (4 - m % 4) % 4, glm::vec2(kX, z)).x;
}
}

TEST_CASE("surf: a wave's crest ends along the coast instead of running the whole beach", "[water]") {
    int uneven = 0, total = 0;
    for (int m = 0; m < 56; ++m) {
        float lo = 1e9f, hi = 0.0f;
        for (float z = kZ0; z <= kZ0 + kLen; z += 4.0f) {
            const float f = crest(m, z);
            lo = std::min(lo, f); hi = std::max(hi, f);
        }
        REQUIRE(hi > 0.0f);
        // Each slot must belong to the chronological set, even across a wrap.
        REQUIRE(hi <= 0.55f + 0.60f * surf::set_of(float(m)) + 1e-5f);
        ++total;
        if (lo < 0.6f * hi) ++uneven;
    }
    // (most waves have a crest that ends or dips somewhere along 600 m of beach; before, every wave was one even line)
    CHECK(uneven >= total * 3 / 4);
}

TEST_CASE("surf: waves come in sets - big ones, then a lull", "[water]") {
    std::vector<float> mean;
    for (int m = 0; m < 28; ++m) {
        float s = 0.0f; int k = 0;
        for (float z = kZ0; z <= kZ0 + kLen; z += 6.0f, ++k) s += crest(m, z);
        mean.push_back(s / float(k));
    }
    // within every run of seven waves (35 s) the biggest is clearly bigger than the smallest
    for (size_t a = 0; a + 7 <= mean.size(); a += 7) {
        const float hi = *std::max_element(mean.begin() + a, mean.begin() + a + 7);
        const float lo = *std::min_element(mean.begin() + a, mean.begin() + a + 7);
        CHECK(hi > 1.6f * lo);
    }
}

TEST_CASE("surf: a wave breaks first where it is highest and the break runs along it (it peels)", "[water]") {
    // On a 1 in 20 beach a wave of height H breaks where the water is about 1.3 H deep, 26 H metres out. Along one crest that
    // place differs by many metres, so the front reaches it at different moments: not one wide break in the same instant.
    const float W = 7.9f, H0 = surf::h0(W), b = 0.05f;
    int peeling = 0, total = 0;
    for (int m = 0; m < 40; ++m) {
        float dmin = 1e9f, dmax = 0.0f;
        for (float z = kZ0; z <= kZ0 + kLen; z += 4.0f) {
            const float hv = H0 * crest(m, z);
            if (hv < 0.15f) continue;      // (too small to break before the swash)
            const float Db = hv * 1.2f / 0.78f / b;
            dmin = std::min(dmin, Db); dmax = std::max(dmax, Db);
        }
        if (dmax <= 0.0f) continue;
        ++total;
        if (dmax - dmin > 8.0f) ++peeling;
    }
    REQUIRE(total > 20);
    CHECK(peeling >= total * 3 / 4);
}

TEST_CASE("surf: the trailing shoulder survives the start of the run-up", "[water]") {
    // At 5 cm depth the bore still has a visible tail a metre behind its nose.
    // Sample both sides of the actual transition, including the local phase.
    constexpr float b = 0.05f;
    const glm::vec2 p(kX + 1.0f, 2700.0f);
    const float phase = surf::phase(p);
    for (int n = 1; n <= 4; ++n) {
        for (int j = 0; j < 4; ++j) {
            const float arrival = surf::kIn + 20.0f * (float(n) - phase - (float(j) + 0.5f) * 0.25f);
            auto level = [&](float offset) {
                return surf::eta(p, -b, b, arrival + offset, 9.5f, glm::vec2(0.0f));
            };
            CAPTURE(n, j);
            CHECK(std::abs(level(-0.001f) - level(0.001f)) < 0.002f);
            CHECK(level(0.001f) > 0.005f);
            CHECK(level(0.35f) > 0.005f);
        }
    }
}

TEST_CASE("surf: the deep water's limit wanders along the coast (no straight end where a shelf sinks)", "[water]") {
    float lo = 9.0f, hi = 0.0f;
    for (float z = kZ0; z <= kZ0 + kLen; z += 3.0f) {
        const float k = surf::deep_k(glm::vec2(kX + 30.0f, z));
        lo = std::min(lo, k); hi = std::max(hi, k);
        REQUIRE(k >= 0.7f);
        REQUIRE(k <= 1.3f);
    }
    CHECK(hi - lo > 0.3f);
}

TEST_CASE("surf: the height is finite, none in deep water nor high up the beach", "[water]") {
    const float W = 7.9f, b = 0.05f;
    for (float t = 0.0f; t < 60.0f; t += 0.37f)
        for (float z = kZ0; z <= kZ0 + 200.0f; z += 17.0f)
            for (float x = kX - 20.0f; x <= kX + 120.0f; x += 1.5f) {
                const float z0 = -(x - kX) * b;
                float brk = 0.0f;
                const float e = surf::eta(glm::vec2(x, z), z0, b, t, W, glm::vec2(0.0f), &brk);
                REQUIRE(std::isfinite(e));
                REQUIRE(e >= 0.0f);
                REQUIRE(e < 3.0f);
                if (z0 < -12.0f || z0 > 2.5f) REQUIRE(e == 0.0f);
            }
}

TEST_CASE("surf: the swash runs up the beach in lobes, not along one contour", "[water]") {
    constexpr float b = 0.05f, W = 9.5f;
    float lo = 1e9f, hi = 0.0f;
    for (float z = kZ0; z < kZ0 + 120.0f; z += 0.5f) {
        const float l = surf::lobe(glm::vec2(kX, z));
        lo = std::min(lo, l); hi = std::max(hi, l);
        // (neighbouring places half a metre apart never differ by a step: the edge is a curve, not teeth)
        CHECK(std::abs(l - surf::lobe(glm::vec2(kX, z + 0.5f))) < 0.12f);
    }
    CHECK(lo >= 0.70f); CHECK(hi <= 1.30f);
    CHECK(hi - lo > 0.2f);
    // the sheet still never climbs over the highest run-up its height allows
    const float top = 1.3f * std::min(1.1f * 1.5f * 1.15f * surf::h0(W), b * surf::run(1.5f * surf::h0(W)));
    for (float t = 0.0f; t < 60.0f; t += 0.25f) CHECK(surf::eta(glm::vec2(kX, kZ0), top + 0.01f, b, t, W, glm::vec2(0.0f)) == 0.0f);
}

TEST_CASE("surf: a front's speed falls to nothing at the shoreline", "[water]") {
    const float R = surf::reach(9.5f);
    CHECK(surf::front_speed(0.0f, R) == 0.0f);
    CHECK(surf::front_speed(5.0f, R) < surf::front_speed(20.0f, R));
    // the time to come in from the zone's edge is the front's own clock
    float D = R, t = 0.0f;
    while (D > 0.05f && t < 60.0f) { D -= surf::front_speed(D, R) * 0.01f; t += 0.01f; }
    CHECK(t > surf::kIn * 0.85f); CHECK(t < surf::kIn * 1.1f);
}

TEST_CASE("surf: the sheet goes up the sand at a walker's to a runner's pace, never like a flood", "[water]") {
    for (float hv : { 0.4f, 1.0f, 1.8f, 2.6f }) {
        const float up = surf::run(hv), secs = surf::kUp * surf::kSwash;      // (thrown up the slope: twice the mean pace at its foot)
        CHECK(2.0f * up / secs < 6.5f); CHECK(up / secs > 0.8f); CHECK(2.0f * up / (surf::kSwash - secs) < 5.0f);
    }
}
