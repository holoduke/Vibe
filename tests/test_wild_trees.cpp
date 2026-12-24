// The newer northern trees and bushes: which stands where (engine/wild_trees.h).
#include "engine/wild_trees.h"
#include "engine/world_props.h"

#include <catch2/catch_test_macros.hpp>
#include <cmath>
#include <cstdio>
#include <set>

using namespace vibe;

namespace {
struct Count { int n = 0; std::set<int> kinds; double scale = 0.0; float lo = 9.f, hi = 0.f; };
// All plants of `cells` x `cells` cells of 128 m where the ground is everywhere as `s` says.
Count plant(wild::Site s, bool bush, int cells = 24, float density = 1.0f) {
    Count c;
    const int g = bush ? wild::kBushGrid : wild::kTreeGrid;
    for (int cz = 0; cz < cells; ++cz) for (int cx = 0; cx < cells; ++cx)
        for (int j = 0; j < g; ++j) for (int i = 0; i < g; ++i) {
            const auto t = wild::try_at(cx, cz, i, j, bush);
            REQUIRE((t.lx >= 0.f && t.lx < wild::kCell && t.lz >= 0.f && t.lz < wild::kCell));
            s.x = float(cx) * wild::kCell + t.lx; s.z = float(cz) * wild::kCell + t.lz;
            const auto p = bush ? wild::bush_at(s, t, density) : wild::tree_at(s, t, density);
            if (p.kind < 0) continue;
            REQUIRE((wild::species(p.kind) == 2) == bush);
            ++c.n; c.kinds.insert(p.kind); c.scale += p.scale;
            c.lo = std::min(c.lo, p.scale); c.hi = std::max(c.hi, p.scale);
        }
    return c;
}
double per_ha(const Count& c, int cells = 24) { return c.n / (cells * cells * 1.6384); }
}

TEST_CASE("wild trees: open land gets copses, woods an understorey, hills dwarf trees, summits none", "[wildtrees]") {
    const wild::Site meadow{ 0, 0, 20.f, .98f, 0.f, 0.f }, wood{ 0, 0, 20.f, .98f, 1.f, 0.f }, hill{ 0, 0, 72.f, .92f, 0.f, 0.f };
    const auto m = plant(meadow, false), w = plant(wood, false), h = plant(hill, false);
    INFO("trees a hectare: meadow " << per_ha(m) << ", wood " << per_ha(w) << ", hill " << per_ha(h));
    CHECK((per_ha(m) > 12.0 && per_ha(m) < 90.0));
    CHECK((per_ha(w) > 30.0 && per_ha(w) < 85.0));
    CHECK((per_ha(h) > 12.0 && per_ha(h) < 80.0));
    CHECK(m.kinds.size() >= 8); CHECK(w.kinds.size() >= 6); CHECK(h.kinds.size() >= 6);
    CHECK(m.hi > 2.f * m.lo);                                     // (small ones and large ones)
    for (int k : w.kinds) CHECK(wild::spec(k).height < 8.f);      // (under a closed canopy only small trees)
    CHECK(h.scale / h.n < m.scale / m.n);
    auto s = hill; s.alt = 131.f;
    CHECK(plant(s, false).n == 0);
    for (auto off : { 0, 1, 2 }) {
        auto q = meadow;
        if (off == 0) q.alt = 1.f; else if (off == 1) q.ny = .55f; else q.allowed = 0.f;      // the shore, a cliff, a place
        CHECK(plant(q, false).n == 0); CHECK(plant(q, true).n == 0);
    }
    const auto b = plant(meadow, true), bh = plant(hill, true);
    INFO("bushes a hectare: meadow " << per_ha(b) << ", hill " << per_ha(bh));
    CHECK((per_ha(b) > 20.0 && per_ha(b) < 160.0)); CHECK((per_ha(bh) > 20.0 && per_ha(bh) < 200.0));
    CHECK(b.kinds.size() >= 5);
    CHECK(plant(meadow, false, 24, .5f).n < m.n);
}

TEST_CASE("wild trees: the open land keeps its views", "[wildtrees]") {
    int open = 0, grove = 0, n = 0;
    for (float z = -6000; z < 6000; z += 60) for (float x = -6000; x < 6000; x += 60) {
        const float c = wild::copse(x, z); ++n; open += c < .02f; grove += c > .5f;
    }
    INFO("open " << double(open) / n << ", copse " << double(grove) / n);
    CHECK(open > n * .60); CHECK(grove > n * .03); CHECK(grove < n * .32);
}

TEST_CASE("wild trees: the closed woods take about half of their trees from the newer kinds", "[wildtrees]") {
    int newer = 0, n = 0; std::set<int> kinds;
    for (float z = 0; z < 3000; z += 13) for (float x = 0; x < 3000; x += 13) for (bool pine : { false, true }) {
        const int k = wild::in_wood(x, z, pine, 25.f, 1.f); ++n;
        if (k < 0) continue;
        ++newer; kinds.insert(k);
        REQUIRE(wild::species(k) == (pine ? 0 : 1));
    }
    CHECK((newer > n * .45 && newer < n * .60)); CHECK(kinds.size() == 6);
    CHECK(wild::in_wood(5.f, 5.f, true, 25.f, 0.f) == -1);
}

TEST_CASE("wild trees: every kind has a leaf of the sheet and a size of its own", "[wildtrees]") {
    for (int k = 0; k < wild::KindCount; ++k) {
        const auto s = wild::spec(k);
        INFO("kind " << k);
        CHECK((s.leaf >= 0 && s.leaf < wild::LeafEnd));
        CHECK((s.height > .4f && s.height < 40.f));
    }
}
