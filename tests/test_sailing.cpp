// The sailing yachts off the coast (engine/sailing.h): deep water, the ship's lane, the wind, each other.
#include <catch2/catch_test_macros.hpp>
#include "engine/sailing.h"
#include "engine/terrain.h"
using namespace vibe;
using namespace vibe::sailing;

TEST_CASE("The yachts keep to deep water, off the cargo ship's lane and off each other", "[sailing]") {
    constexpr float sea = 19.9f;      // (a metre under the datum, 0.3 m of tide)
    for (float t = 0; t < 3600; t += 5) {
        Point p[kCount];
        for (int i = 0; i < kCount; ++i) {
            p[i] = place(i, t);
            const vec2 q = p[i].at;
            for (int k = 0; k < 4; ++k) { const vec2 e = q + ahead(p[i].yaw + float(k) * kPi / 2) * 25.0f; INFO("yacht " << i << " at " << q.x << " " << q.y); REQUIRE(world_ground_height(e.x, e.y, 20.9f, 5) < sea - 0.3f - kDraught - 1.0f); }
            CHECK_FALSE((q.x > kLane0.x && q.x < kLane1.x && q.y > kLane0.y && q.y < kLane1.y));
        }
        for (int i = 0; i < kCount; ++i) for (int j = 0; j < i; ++j) REQUIRE(glm::distance(p[i].at, p[j].at) > 100.0f);
    }
}
TEST_CASE("A yacht at anchor swings clear of the shore whatever the wind does", "[sailing]") {
    for (int d = -26; d <= 26; d += 2) for (int i = kSailing; i < kCount; ++i) for (float t = 0; t < 3600; t += 60) {
        const float a = std::atan2(kWind.y, kWind.x) + float(d) * kDeg; const Point p = place(i, t, { std::cos(a), std::sin(a) });
        CHECK(world_ground_height(p.at.x, p.at.y, 20.9f, 5) < 19.6f - kDraught - 0.8f);
        CHECK(std::cos(p.yaw - std::atan2(-std::cos(a), std::sin(a))) > 0.9f);      // (head to wind)
    }
}
TEST_CASE("Every leg of a round can be sailed, and she tacks", "[sailing]") {
    for (const Round& r : rounds()) {
        CHECK(std::abs(3600.0f / r.period - std::round(3600.0f / r.period)) < 1e-3f);
        CHECK(r.rate > 0.80f); CHECK(r.rate < 1.25f);
        float into = 0; int tacks = 0, gybes = 0; float was = off_wind(r.at(0).yaw, kWind); Point q = r.at(0);
        for (float t = 0.25f; t <= r.period; t += 0.25f) {
            const Point p = r.at(t); const float off = off_wind(p.yaw, kWind);
            CHECK(glm::distance(p.at, q.at) < 4.3f * 0.25f); CHECK(glm::distance(p.at, q.at) > 1.0f * 0.25f);
            CHECK(std::abs(wrap(p.yaw - q.yaw)) < 0.25f * 0.16f);
            CHECK(glm::dot(glm::normalize(p.at - q.at), ahead(p.yaw)) > 0.97f);      // (bow first)
            if (std::abs(off) < 55 * kDeg) into += 0.25f;
            if (off * was < 0) ++(std::abs(off) < 1.5f ? tacks : gybes);
            was = off; q = p;
        }
        CHECK(into < 0.16f * r.period);                                              // (only in the tacks themselves)
        CHECK(tacks >= 2); CHECK(gybes >= 1); CHECK((tacks + gybes) % 2 == 0);
    }
}
TEST_CASE("The sails stand on the lee side, swing over without a jump, and she heels to them", "[sailing]") {
    for (float wind : { 4.0f, 7.9f, 12.0f, 16.0f }) {
        Trim was = trim({ {}, 0, 0, 3.0f }, kWind, wind);
        for (int d = 1; d <= 720; ++d) {
            const Point p{ {}, float(d) * 0.5f * kDeg, 0, 3.0f }; const Trim t = trim(p, kWind, wind);
            const float lee = glm::dot(kWind, right(p.yaw));                         // (+: it blows to starboard)
            if (std::abs(t.off) > 40 * kDeg && std::abs(t.off) < 150 * kDeg) { CHECK(lee * t.boom > 0); CHECK(lee * t.heel > 0); CHECK(std::abs(t.full) > 0.5f); }
            CHECK(std::abs(t.heel) < 25.5f * kDeg); CHECK(std::abs(t.boom - was.boom) < 14 * kDeg); CHECK(std::abs(t.full - was.full) < 0.2f);
            was = t;
        }
    }
    const float beating = std::abs(trim({ {}, 0, 0, 3.0f }, kWind, 7.9f).heel) / kDeg;      // (north: 70 degrees off, a sea breeze)
    CHECK(beating > 7.0f); CHECK(beating < 20.0f);
}
TEST_CASE("Yachts go in for the night and stay in in a storm", "[sailing]") {
    int day = 0, night = 0; for (int i = 0; i < kCount; ++i) { day += out(i, 13, 7.9f, 0, 0); night += out(i, 1, 7.9f, 0, 0); CHECK_FALSE(out(i, 13, 28, 1, 0)); }
    CHECK(day == kCount); CHECK(night == 4);
}
