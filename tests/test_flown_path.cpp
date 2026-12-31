// The film's aircraft flies its points as an aircraft does (engine/flown_path.h).
#include "engine/flown_path.h"

#include <catch2/catch_test_macros.hpp>

#include <cmath>
#include <cstdio>
#include <cstdlib>

using namespace vibe;

TEST_CASE("flown path: it rolls into the turn, the turn follows the roll, and it holds its height", "[flownpath]") {
    flown::Limits l{ 130.0f, 1.21f };
    const glm::vec3 pts[]{ { -2900.0f, 330.0f, 7100.0f }, { -2840.0f, 330.0f, 4860.0f }, { -1200.0f, 330.0f, 4820.0f }, { 1400.0f, 620.0f, 4500.0f } };
    flown::State s; s.pos = pts[0]; s.heading = flown::bearing(pts[0], pts[1]);
    size_t wp = 1; const bool say = std::getenv("VIBE_FLOWN_REPORT") != nullptr;
    float most_bank = 0.0f, most_roll = 0.0f, most_acc = 0.0f, low = 1e9f, high = -1e9f, was_roll = 0.0f, was_turn = 0.0f, was_heading = s.heading, began = -1.0f, turning = -1.0f, top = -1e9f, jerk = 0.0f, over = 0.0f, most_n = 0.0f;
    constexpr float dt = 1.0f / 60.0f;
    for (int i = 0; i < 2500; ++i) {
        const float t = float(i) * dt;
        if (wp < 3) { const float corner = flown::wrap(flown::bearing(pts[wp], pts[wp + 1]) - flown::bearing(s.pos, pts[wp])); if (glm::length(glm::vec2(pts[wp].x - s.pos.x, pts[wp].z - s.pos.z)) < std::max(flown::lead(l, corner), 60.0f)) { ++wp; if (say) std::printf("  %.2f s: on to point %zu\n", double(t), wp); } }
        flown::step(s, pts[wp], l, dt);
        const float turn = flown::wrap(s.heading - was_heading) / dt; was_heading = s.heading;
        if (say && i % 15 == 0 && t > 10.0f) std::printf("%5.2f  at %6.0f %4.0f %6.0f  heading %5.1f (%5.1f a s)  bank %5.1f (%5.1f a s)  n %.2f  climb %5.1f  ailerons %5.2f  elevator %5.2f\n", double(t), double(s.pos.x), double(s.pos.y), double(s.pos.z), double(glm::degrees(s.heading)), double(glm::degrees(turn)), double(glm::degrees(s.bank)), double(glm::degrees(s.roll)), double(s.n), double(glm::degrees(s.climb)), double(s.aileron), double(s.elevator));
        most_bank = std::max(most_bank, std::abs(s.bank)); most_roll = std::max(most_roll, std::abs(s.roll)); most_acc = std::max(most_acc, std::abs(s.roll - was_roll) / dt); was_roll = s.roll; most_n = std::max(most_n, s.n);
        if (i > 2) jerk = std::max(jerk, std::abs(turn - was_turn) / dt); was_turn = turn;
        if (began < 0.0f && s.bank > 0.10f) began = t; if (turning < 0.0f && turn > 0.10f) turning = t;
        if (wp < 3) { low = std::min(low, s.pos.y); high = std::max(high, s.pos.y); }
        if (wp == 2 && s.heading > flown::bearing(pts[1], pts[2])) over = std::max(over, s.heading - flown::bearing(pts[1], pts[2]));
        top = std::max(top, s.climb);
        // its nose stands over where it goes, and its top is square on it
        CHECK(glm::dot(s.fwd, glm::normalize(s.vel)) > 0.96f); CHECK(std::abs(glm::dot(s.fwd, s.up)) < 1e-3f);
    }
    CHECK(most_bank > 1.0f); CHECK(most_bank < l.bank + 0.06f); CHECK(most_roll < flown::kRoll + 0.05f); CHECK(most_acc < flown::kRollAcc + 0.05f);
    CHECK(turning - began > 0.25f);                      // the roll comes first, then the turn
    CHECK(jerk < 0.25f);                                 // (rad/s2: it was two radians a second gained in a tenth)
    CHECK(high - low < 14.0f);                           // it holds its height round the bend
    CHECK(over < 0.10f);                                 // and comes out on its way, not past it
    CHECK(top > 0.14f); CHECK(most_n < flown::kMostG + 0.01f); CHECK(s.pos.y > 480.0f);
}
