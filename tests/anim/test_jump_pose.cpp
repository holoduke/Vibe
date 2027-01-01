// A plain jump seen from outside (anim/jump_pose.h): what the drawn body does with a jump the controller makes in one frame.
#include "anim/jump_pose.h"

#include <catch2/catch_all.hpp>

#include <vector>

using namespace vibe::anim;

namespace {
struct Seen { float t, h, hips, foot[2], lean; };      // (the drawn hips and feet over the ground, as high as they would stand)
// the game's own jump: 8.5 m/s up, 34 m/s2 down, at `flat` m/s over the ground
std::vector<Seen> leap(float flat, float dt = 1.0f / 60.0f) {
    jump::State s;
    jump::update(s, true, true, 2.0f, 0.0f, flat, 0.0f, dt);
    std::vector<Seen> out;
    float y = 0.0f, vy = 8.5f, t = 0.0f;
    while (true) {
        y += vy * dt; vy -= 34.0f * dt; t += dt;
        if (y <= 0.0f) break;
        jump::update(s, false, true, 2.0f + y, vy, flat, (vy + std::sqrt(vy * vy + 2.0f * 34.0f * y)) / 34.0f, dt);
        out.push_back({ t, y, y - s.hips, { y + s.foot[0], y + s.foot[1] }, s.lean });
    }
    jump::update(s, true, true, 2.0f, 0.0f, flat, 0.0f, dt);
    REQUIRE(s.hips < 0.02f);
    REQUIRE(s.foot[0] == 0.0f);
    return out;
}
}

TEST_CASE("a jump from a stand: he bends and pushes off, draws his knees up, and his feet are down for the ground", "[anim][jump]") {
    const auto j = leap(0.0f);
    float lowest = 0.0f, tuck = 0.0f, was = 0.0f, quickest = 0.0f, lean = 0.0f;
    for (const Seen& s : j) {
        INFO("at " << s.t << " s: capsule " << s.h << ", hips " << s.hips << ", feet " << s.foot[0] << " " << s.foot[1]);
        if (s.t < 0.07f) { CHECK(std::abs(s.foot[0]) < 0.02f); CHECK(std::abs(s.foot[1]) < 0.02f); }      // (still on the ground)
        CHECK(s.foot[0] > -0.01f);
        CHECK(s.hips < s.foot[0] + 0.12f);                          // (no leg longer than it is)
        CHECK(s.hips - s.foot[0] > -0.45f);                         // (nor folded up to nothing)
        lowest = std::min(lowest, s.hips); lean = std::max(lean, s.lean);
        tuck = std::max(tuck, s.foot[0] - s.hips);
        quickest = std::max(quickest, std::abs(s.hips - was)); was = s.hips;
        if (s.t > 0.28f) CHECK(std::abs(s.hips - s.h) < 0.01f);     // (caught up: from the top on he is where the controller is)
    }
    CHECK(lowest < -0.10f);
    CHECK(tuck > 0.26f);
    CHECK(lean > 0.25f);
    CHECK(quickest < 8.5f / 60.0f * 1.35f);                         // (no quicker after it than about the jump itself)
    CHECK(std::abs(j.back().foot[0] - j.back().h) < 0.03f);         // (the legs out again when he lands)
}

TEST_CASE("a runner's jump is left to the take: only the knees come up a little", "[anim][jump]") {
    for (const Seen& s : leap(4.0f)) { CHECK(s.hips == Catch::Approx(s.h)); CHECK(s.foot[0] - s.h < 0.13f); CHECK(s.foot[0] >= s.h - 1e-4f); }
    // (walking: part of what he does from a stand)
    const auto behind = [](float flat) { float most = 0.0f; for (const Seen& s : leap(flat)) most = std::max(most, s.h - s.hips); return most; };
    CHECK(behind(1.5f) > 0.3f * behind(0.0f));
    CHECK(behind(1.5f) < 0.8f * behind(0.0f));
}

TEST_CASE("a step off an edge is no jump, and who is on the ground does nothing of it", "[anim][jump]") {
    jump::State s;
    jump::update(s, true, true, 0.0f, 0.0f, 0.0f, 0.0f, 0.016f);
    for (int i = 0; i < 40; ++i) { jump::update(s, false, true, -0.1f * float(i), -0.5f * float(i), 0.0f, 0.2f, 0.016f); REQUIRE(s.hips == 0.0f); REQUIRE(s.foot[0] == 0.0f); REQUIRE(s.lean == 0.0f); }
}
