// The giant boulders: where they come to rest (engine/giant_boulders.h, bruna_giants.h).
#include "engine/bruna_giants.h"
#include <catch2/catch_test_macros.hpp>
#include <cstdio>
using namespace vibe;

TEST_CASE("giant boulders: a block runs down a slope and stops on the flat", "[giants]") {
    const auto g = [](float x, float) { return x < 0.f ? -.6f * x : 0.f; };   // (a 31 degree slope, then a plain)
    glm::vec2 p(-300.f, 10.f), q = p;
    REQUIRE(giants::run_down(g, p, .4f, 3.f));
    CHECK(p.x > 0.f);
    CHECK(p.x < 200.f);
    CHECK(std::abs(p.y - 10.f) < .01f);
    REQUIRE(giants::run_down(g, q, .7f, 3.f));                                // (more drag than slope: it hardly leaves)
    CHECK(q.x < -200.f);
}

TEST_CASE("giant boulders: on the volcano they lie clear of the road, the lava and each other", "[giants]") {
    const auto& L = volcano::giant_boulders();
    int huge = 0, broken = 0, bench = 0, high = 0;
    for (size_t i = 0; i < L.size(); ++i) {
        const auto& b = L[i];
        const float r = b.size * giants::reach(b.kind);
        const auto s = volcano::sample(b.at.x, b.at.y, false);
        CHECK(s.road > 13.f + r);
        CHECK_FALSE(volcano::touches_lava(b.at.x, b.at.y, 4.f + r));
        for (size_t j = 0; j < i; ++j)
            CHECK(glm::distance(b.at, L[j].at) > .9f * (r + L[j].size * giants::reach(L[j].kind)));
        huge += b.size >= 1.9f; broken += b.kind >= giants::Split; high += s.height > 400.f; bench += s.height < 250.f;
        if (b.size > 1.6f) std::printf("[giants] %s x %.2f at (%.0f, %.0f, %.0f) yaw %.2f slope %.0f deg, road %.0f m\n", giants::name(b.kind), double(b.size),
                                       double(b.at.x), double(s.height), double(b.at.y), double(b.yaw), double(57.3f * b.tilt), double(s.road));
    }
    std::printf("[giants] %zu: %d huge, %d broken, %d above 400 m, %d below 250 m\n", L.size(), huge, broken, high, bench);
    CHECK(L.size() > 90);
    CHECK((huge >= 6 && huge <= 9));
    CHECK(broken > 20);
    CHECK((high > 10 && bench > 10));
}

TEST_CASE("giant boulders: one face sheds a trail that ends at the foot of the slope", "[giants]") {
    const auto g = [](float x, float) { return x < 0.f ? -.8f * x : 0.f; };   // (a 39 degree face, then a plain)
    const auto start = [](giants::Rng& r, glm::vec2& p) { p = { r.in(-400.f, -200.f), r.in(-3000.f, 3000.f) }; return true; };
    const auto free = [](glm::vec2, float) { return true; };
    const auto one = giants::place({ 2, 6, 6, 5u }, g, start, free);
    const auto many = giants::place({ 2, 6, 6, 5u, 5, 24, .35f }, g, start, free);
    CHECK(many.size() > one.size() * 2);
    int foot = 0, broken = 0, fresh = 0;
    for (size_t i = 0; i < many.size(); ++i) {
        const auto& b = many[i];
        foot += b.at.x > -30.f;
        broken += b.kind == giants::Split || b.kind == giants::Fallen;
        fresh += giants::fresh(b);
        for (size_t j = 0; j < i; ++j)
            CHECK(glm::distance(b.at, many[j].at) > .9f * (b.size * giants::reach(b.kind) + many[j].size * giants::reach(many[j].kind)));
    }
    CHECK(foot > int(many.size()) * 9 / 10);
    CHECK(broken > 8);
    CHECK((fresh > 0 && fresh < broken));                                     // (some breaks fresh, some long weathered)
}
