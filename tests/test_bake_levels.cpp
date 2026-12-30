// Which levels of the baked ground are kept while flying (engine/bake_levels.h): none made for ground nearer than the
// eye is high, and at an aircraft's speed none whose strips cost more texels a second than allowed.
#include "engine/bake_levels.h"
#include "engine/bake_tiles.h"
#include "engine/foot_ground.h"

#include <catch2/catch_test_macros.hpp>

using namespace vibe;

TEST_CASE("bake levels: fill coarse levels first and stop at the ground budget", "[bakelevels]") {
    bake_tiles::Level levels[5];
    clipmap::Updates work;
    for (int step = 0; step < 20; ++step) {
        work.clear();
        bake_tiles::schedule(work, levels, 3, 256, false);
        CHECK(work.texels() == (step < 4 ? 16u : 4u) * 256 * 256);
        CHECK(levels[4].ready() == (step >= 3));
        CHECK(levels[3].ready() == (step == 19));
        CHECK(levels[2].full_redraw());
    }
}

TEST_CASE("bake levels: a second jump adds only newly exposed tiles during a refill", "[bakelevels]") {
    constexpr int t = 256, n = 8 * t;
    bake_tiles::Level levels[5];
    levels[4].pending = 0;
    clipmap::Updates work;
    work.add(4, {0, 0, 3 * t, n});
    bake_tiles::schedule(work, levels, 4, t, false);
    CHECK(work.texels() == 8u * t * t);
    CHECK_FALSE(levels[4].ready());
    work.clear();
    work.add(4, {2 * t, 0, 4 * t, n});
    bake_tiles::schedule(work, levels, 4, t, false);
    CHECK(work.texels() == 8u * t * t);
    CHECK_FALSE(levels[4].ready());
    const auto left = std::popcount(levels[4].pending);
    CHECK(left == 18);
    for (int step = 0; step < 2; ++step) {
        work.clear();
        bake_tiles::schedule(work, levels, 4, t, false);
        CHECK(work.texels() == (step ? 2u : 16u) * t * t);
        CHECK(levels[4].ready() == (step == 1));
    }
}

TEST_CASE("bake levels: wrapped jumps retain untouched tiles and include edits during recovery", "[bakelevels]") {
    constexpr int n = 2048, t = n / 8;
    bake_tiles::Level levels[2]{};
    for (auto& level : levels) level.pending = 0;
    clipmap::Updates work;
    // Two columns split across the physical seam, touching the last bit of the mask.
    work.wrap(1, n, {-t, 0, t, n});
    work.add(0, {32, 32, 36, 36});
    uint32_t drawn = 0;
    for (int frame = 0; frame < 5; ++frame) {
        if (frame == 1) work.add(1, {300, 12, 304, 16});
        bake_tiles::schedule(work, levels, 0, t, true);
        CHECK(work.texels() <= 4u * t * t);
        CHECK(levels[0].ready());
        CHECK(levels[1].ready() == (frame == 4));
        for (const auto& r : work.rects()) {
            if (r.level == 0) CHECK(frame == 0);
            else if (r.width() == 4) CHECK(frame == 1);
            else CHECK((r.box.z <= t || r.box.x >= n - t));
        }
        drawn += work.texels();
        work.clear();
    }
    CHECK(drawn == 16u * t * t + 32u);
}

namespace {
bake_levels::In at(float h, float v, float t0 = 1.6f) {
    bake_levels::In in;
    in.h = h; in.speed = v; in.t0 = t0;
    return in;
}
// texels a second the strips of level l and all coarser ones cost at this speed
double strip_rate(const bake_levels::In& in, int l) {
    double r = 0.0;
    for (int k = l; k < in.levels; ++k) r += 2.0 * in.size * double(in.speed) / (double(in.texel0) * double(1 << k));
    return r;
}
}  // namespace

TEST_CASE("bake levels: on the ground every level is kept, whatever the speed", "[bakelevels]") {
    for (float v : { 0.0f, 30.0f, 90.0f, 300.0f }) {
        CHECK(bake_levels::first_level(at(0.0f, v)) == 0);
        CHECK(bake_levels::first_level(at(1.7f, v)) == 0);
        CHECK(bake_levels::first_level(at(bake_levels::kFlyingH, v)) == 0);
    }
}

TEST_CASE("bake levels: a level that is left out is one no ground on screen reads", "[bakelevels]") {
    // level l is read for ground from t0 x 2^l (blended with l + 1): standing still in the air, the first level kept
    // must be made for a distance no greater than the eye's height
    for (float t0 : { 0.8f, 1.6f, 3.2f })
        for (float h = 31.0f; h < 6000.0f; h *= 1.07f) {
            const auto in = at(h, 0.0f, t0);
            const int l = bake_levels::first_level(in);
            CHECK(l >= 0); CHECK(l <= in.levels - 1);
            if (l < in.levels - 1) CHECK(t0 * float(1 << l) <= h * 0.5f + 1e-3f);      // (one level of margin)
            if (l > 0 && l < in.levels - 1) CHECK(t0 * float(1 << (l + 1)) > h * 0.25f);      // (and not more than that)
        }
    CHECK(bake_levels::first_level(at(2000.0f, 0.0f)) == 9);      // (2 km up: the last level alone)
}

TEST_CASE("bake levels: in the air the strips stay under the allowance", "[bakelevels]") {
    for (float v : { 20.0f, 45.0f, 90.0f, 150.0f, 200.0f, 290.0f, 400.0f }) {
        const auto in = at(40.0f, v);
        const int l = bake_levels::first_level(in);
        if (l < in.levels - 1) CHECK(strip_rate(in, l) <= double(in.rate) * 1.001);
        // ... and no level more is given up than that takes
        const int by_h = bake_levels::first_level(at(40.0f, 0.0f));
        if (l > by_h) CHECK(strip_rate(in, l - 1) > double(in.rate));
    }
    // the faster, the coarser; never finer when higher
    int last = 0;
    for (float v = 0.0f; v <= 400.0f; v += 5.0f) { const int l = bake_levels::first_level(at(60.0f, v)); CHECK(l >= last); last = l; }
    last = 0;
    for (float h = 31.0f; h <= 4000.0f; h += 7.0f) { const int l = bake_levels::first_level(at(h, 120.0f)); CHECK(l >= last); last = l; }
}

TEST_CASE("bake levels: a height at a step's edge does not fill and drop a level over and over", "[bakelevels]") {
    // find a height where the level steps, then wobble 5 % round it: one change at most
    const float t0 = 1.6f;
    float edge = 0.0f;
    for (float h = 100.0f; h < 400.0f; h += 0.5f)
        if (bake_levels::first_level(at(h + 0.5f, 0.0f, t0)) > bake_levels::first_level(at(h, 0.0f, t0))) { edge = h + 0.25f; break; }
    REQUIRE(edge > 0.0f);
    int cur = bake_levels::first_level(at(edge * 0.9f, 0.0f, t0)), changes = 0;
    for (int i = 0; i < 200; ++i) {
        const int n = bake_levels::next_first_level(cur, at(edge * ((i & 1) ? 1.05f : 0.95f), 0.0f, t0));
        if (n != cur) ++changes;
        cur = n;
    }
    CHECK(changes <= 1);
    // coming down for good, the finer levels come back; landed, all of them at once
    CHECK(bake_levels::next_first_level(8, at(100.0f, 0.0f, t0)) < 8);
    CHECK(bake_levels::next_first_level(8, at(2.0f, 0.0f, t0)) == 0);
}

TEST_CASE("bake levels: the ground before the feet is kept only while it is looked at, on foot", "[bakelevels]") {
    using namespace foot_ground;
    constexpr float fov = 1.4f;
    const auto seen = [&](float eye, float down, float rise) {      // eye over flat (or rising) ground, the view's middle `down` under the horizon
        float over[kSamples];
        for (int i = 0; i < kSamples; ++i) over[i] = eye - rise * float(i) * kStep;
        return share(over, down + 0.5f * fov, fov);
    };
    CHECK_FALSE(worth(false, seen(1.7f, -0.3f, 0.0f)));     // looking a little up
    CHECK(worth(false, seen(1.7f, 0.3f, 0.0f)));
    CHECK(worth(false, seen(1.7f, 0.9f, 0.0f)));
    CHECK(seen(1.7f, 0.9f, 0.0f) > seen(1.7f, 0.3f, 0.0f));
    CHECK(seen(1.7f, 0.1f, 0.4f) > seen(1.7f, 0.1f, 0.0f)); // ground that rises ahead comes nearer
    CHECK(seen(4.0f, 0.9f, 0.0f) == 0.0f);                  // a camera above and behind: none of it
    // Upright on a wide screen (44 degrees high): level ground begins at 4 m, a bank to one side does not.
    const auto wide = [&](float way, float rise) {
        float over[kSamples];
        for (int i = 0; i < kSamples; ++i) over[i] = 1.7f - rise * float(i) * kStep;
        return share(over, 0.05f + 0.387f, 0.774f, way);
    };
    for (const float w : kWay) CHECK(wide(w, 0.0f) == 0.0f);
    CHECK(worth(false, wide(0.0f, 0.15f)));                 // (3.2 to 3.7 m counts)
    CHECK(worth(false, wide(0.7f, 0.35f)));
    CHECK(wide(0.7f, 0.2f) < wide(0.0f, 0.2f));             // (the picture's lower corners see further out)
    // At the edge neither flickers.
    CHECK(worth(true, 0.003f));
    CHECK_FALSE(worth(false, 0.003f));
    CHECK(worth(false, 0.03f));                             // (upright, looking ahead)
    CHECK_FALSE(worth(true, 0.0f));
    CHECK(allowed(0, 1.6f) == 2);
    CHECK(allowed(2, 3.4f) == 2);
    CHECK(allowed(1, 3.4f) == 1);
    CHECK(allowed(2, 6.0f) == 1);
    CHECK(allowed(1, 9.0f) == 1);
    CHECK(allowed(0, 9.0f) == 0);
    CHECK(allowed(2, 20.0f) == 0);
}

TEST_CASE("bake levels: a small step of the automatic scale redraws nothing, a large one does", "[bakelevels]") {
    using bake_levels::outgrown;
    const auto t0 = [](float h) { return std::min(3.2f, 0.0075f * h / 1.68f); };
    CHECK(outgrown(t0(360), 0.0f, 2.0f, 0.0f));                         // never made
    CHECK_FALSE(outgrown(t0(396), t0(360), 1.75f, 2.0f));               // 0.50 -> 0.55
    CHECK_FALSE(outgrown(t0(360), t0(396), 2.0f, 1.75f));
    CHECK(outgrown(t0(482), t0(360), 1.5f, 2.0f));                      // 0.50 -> 0.67
    CHECK(outgrown(t0(720), t0(360), 0.0f, 2.0f));                      // the upscaler off
    // Drift is measured from what was MADE, so small steps add up until one redraws.
    float made = t0(360); int redraws = 0;
    for (float h = 360; h <= 700; h *= 1.05f) if (outgrown(t0(h), made, 0.0f, 0.0f)) { made = t0(h); ++redraws; }
    CHECK(redraws >= 1);
    CHECK(redraws <= 3);
}

TEST_CASE("a long strip of far ground is drawn in slices that join", "[bake]") {
    // (a new window of the road field: 4 km x 600 m, level 8's texels - and odd boxes, a narrow one, one row)
    const int left = 256 * 256 / 2;
    for (const glm::ivec4 b : { glm::ivec4(-817, 1201, 733, 1437), glm::ivec4(5, -9, 1905, 7), glm::ivec4(0, 0, 90000, 11), glm::ivec4(3, 3, 7, 4) }) {
        int z = b.y, frames = 0;
        while (z < b.w && ++frames < 2000) {
            const int e = bake_tiles::slice_end(b.x, b.z, z, b.w, left);
            REQUIRE(e > z);
            REQUIRE(e <= b.w);
            REQUIRE((e == b.w || (e & 3) == 0));                                       // whole blocks: no slice draws into the next
            REQUIRE((b.z - b.x) * (e - z) <= std::max(left, 8 * (b.z - b.x)));        // never much more than a frame's share
            z = e;
        }
        CHECK(z == b.w);
        CHECK(frames <= 2 + 5 * ((b.z - b.x) * (b.w - b.y) / left));
    }
}

TEST_CASE("a fill of the ground's pictures draws as many tiles as the card has time for", "[bakelevels]") {
    constexpr int t = 256;
    bake_tiles::Pace pace;
    CHECK(pace.tiles() == 16);                       // (nothing measured yet: as many as ever)
    pace.measured(24.0f, 4u * t * t, t);             // beside a paved place: 6 ms a tile
    CHECK(pace.tiles() == 1);
    pace.measured(0.1f, 4u * t, t);                  // (a thin strip says nothing about a tile)
    CHECK(pace.tiles() == 1);
    for (int i = 0; i < 30; ++i) pace.measured(4.0f, 16u * t * t, t);      // open land: soon quick again
    CHECK(pace.tiles() == 16);
    CHECK(pace.near_tiles() == 1);                   // the ground before the feet: no hurry while the ground is cheap ...
    for (int i = 0; i < 30; ++i) pace.ground(6.0f);
    CHECK(pace.near_tiles() == 4);                   // ... four a frame while a bank is worked out per pixel ...
    pace.measured(300.0f, t * t, t);                 // never none at all
    CHECK(pace.tiles() == 1);
    CHECK(pace.near_tiles() == 1);                   // ... but not where a tile costs more than the bank
    // ... and a fill with one tile a frame gets there: every tile once.
    bake_tiles::Level levels[2];
    clipmap::Updates work;
    int frames = 0;
    while (!levels[0].ready() && ++frames < 500) {
        work.clear();
        bake_tiles::schedule(work, levels, 0, t, false, 1);
        CHECK(work.texels() == uint32_t(t * t));
    }
    CHECK(frames == 128);
}
