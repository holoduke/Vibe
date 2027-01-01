// The mark that says where a shot came from (engine/hurt_mark.h)
#include <catch2/catch_test_macros.hpp>
#include <catch2/catch_approx.hpp>

#include "engine/hurt_mark.h"

using namespace vibe;
using Catch::Approx;

TEST_CASE("a hit's mark points at who fired, whichever way one looks", "[hurt]") {
    // (yaw 0 looks along -Z; the right hand is +X)
    const glm::vec3 north(0.0f, 0.0f, -1.0f), east(1.0f, 0.0f, 0.0f);
    hurt_mark::Ring r;
    hurt_mark::add(r, { -1.0f, -0.2f, 0.0f });                                   // flew west: fired from the east
    const glm::vec3 from = r.m[0].from;
    CHECK(from.x == Approx(1.0f));
    CHECK(from.y == 0.0f);
    CHECK(hurt_mark::bearing(from, north) == Approx(1.5707963f));                // on the right
    CHECK(hurt_mark::bearing(from, east) == Approx(0.0f).margin(1e-5));          // turned toward him: at the top
    CHECK(hurt_mark::bearing(from, -north) == Approx(-1.5707963f));              // on the left
    CHECK(std::abs(hurt_mark::bearing(from, -east)) == Approx(3.1415927f));      // behind
}

TEST_CASE("one gun keeps one mark, others get their own, and they fade", "[hurt]") {
    hurt_mark::Ring r;
    const auto seen = [&] { int n = 0; for (const auto& k : r.m) n += hurt_mark::strength(k.age) > 0.0f; return n; };
    CHECK(seen() == 0);
    hurt_mark::add(r, { 1.0f, 0.0f, 0.0f });
    hurt_mark::step(r, 0.3f);
    hurt_mark::add(r, { 1.0f, 0.0f, 0.2f });
    CHECK(seen() == 1);
    hurt_mark::add(r, { -1.0f, 0.0f, 0.0f });
    hurt_mark::add(r, { 0.0f, 0.0f, 1.0f });
    hurt_mark::add(r, { 0.0f, 0.0f, -1.0f });
    CHECK(seen() == 4);
    hurt_mark::step(r, 0.1f);
    hurt_mark::add(r, { 0.7f, 0.0f, 0.7f });                                     // a fifth: takes a place, never more than four
    CHECK(seen() == 4);
    hurt_mark::add(r, { 0.0f, -1.0f, 0.0f });                                    // from straight above: no side
    CHECK(seen() == 4);
    float last = 2.0f;
    for (float a = 0.0f; a < hurt_mark::kLife; a += 0.05f) { const float k = hurt_mark::strength(a); CHECK(k <= last); last = k; }
    hurt_mark::step(r, hurt_mark::kLife);
    CHECK(seen() == 0);
}

TEST_CASE("the picture's edge is reddest on the side the shot came from", "[hurt]") {
    const glm::vec4 right = hurt_mark::edges(1.5707963f), behind = hurt_mark::edges(3.1415927f);
    CHECK(right.y == Approx(1.0f));
    CHECK(right.x < 0.3f);
    CHECK(behind.w == Approx(1.0f));
    for (int i = 0; i < 4; ++i) { CHECK(right[i] >= 0.25f); CHECK(behind[i] >= 0.25f); }
}
