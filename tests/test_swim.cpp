// In the water (game/swim.h, player.cpp): when he swims, how he floats, how fast, and out of it over an edge.
#include "game/player.h"

#include <catch2/catch_test_macros.hpp>

#include <cmath>
#include <vector>

using namespace vibe;
using namespace vibe::game;

namespace {
constexpr float kDt = 1.0f / 120.0f;
struct Pool {
    Player p;
    PlayerInput in;
    std::vector<collision::AABB> boxes;
    float t = 0.0f, swell = 0.0f, period = 6.0f;
    Pool() { in.swim = true; p.position = glm::vec3(0.0f, swim::kFloatEye - Player::kEyeOffsetStand, 0.0f); p.yaw = 0.0f; }
    float water() const { return swell * std::sin(6.2831853f * t / period); }
    void run(float secs) { for (int i = 0; i < int(secs / kDt); ++i) { t += kDt; in.water_y = water(); update_player(p, in, boxes, kDt, boxes.size()); } }
    float eye() const { return p.position.y + Player::kEyeOffsetStand - water(); }
    float speed() const { return glm::length(glm::vec2(p.velocity.x, p.velocity.z)); }
};
}  // namespace

TEST_CASE("the feet let go where they no longer reach, and a wave does not change it", "[swim]") {
    swim::Depth d;
    auto run = [&](float depth, float secs) { for (int i = 0; i < int(secs / kDt); ++i) d.update(true, depth, kDt); return d.afloat; };
    CHECK_FALSE(run(1.2f, 2.0f));
    CHECK_FALSE(run(1.4f, 0.1f));      // (a crest goes by)
    CHECK_FALSE(run(1.1f, 0.5f));
    CHECK(run(1.35f, 0.5f));
    CHECK(run(1.2f, 2.0f));            // (between the two he goes on as he was)
    CHECK(run(1.0f, 0.1f));            // (a trough)
    CHECK(run(1.3f, 0.3f));
    CHECK_FALSE(run(1.05f, 0.5f));
    CHECK(d.update(true, 1.6f, kDt));  // (jumped in: at once)
    CHECK_FALSE(d.update(false, 1.6f, kDt));
}

TEST_CASE("wading gets slower with the depth", "[swim]") {
    CHECK(swim::wade_pace(0.0f) == 1.0f);
    float last = 1.0f;
    for (float x = 0.1f; x < 1.4f; x += 0.05f) { const float w = swim::wade_pace(x); CHECK(w <= last + 1e-6f); CHECK(last - w < 0.06f); last = w; }
    CHECK(last < 0.27f);
    CHECK(last > 0.2f);
}

TEST_CASE("he floats with the eye over the water, on the swell too, and looking down does not push him under", "[swim]") {
    Pool w;
    w.run(4.0f);
    CHECK(std::abs(w.eye() - swim::kFloatEye) < 0.02f);
    w.swell = 0.5f; w.t = 0.0f;
    w.in.fwd = true; w.p.pitch = -0.9f;
    float worst = 0.0f;
    for (int i = 0; i < 1200; ++i) { w.run(kDt * 1.5f); if (i > 60) worst = std::max(worst, std::abs(w.eye() - swim::kFloatEye)); }
    CHECK(worst < 0.10f);
}

TEST_CASE("the paces: calm, fast, and a glide to a stop", "[swim]") {
    Pool w;
    w.in.fwd = true;
    w.run(3.0f);
    CHECK(std::abs(w.speed() - swim::kCalm) < 0.05f);
    w.in.sprint = true;
    w.run(3.0f);
    CHECK(std::abs(w.speed() - swim::kFast) < 0.05f);
    w.in.fwd = w.in.sprint = false;
    w.run(0.5f);
    CHECK(w.speed() > 1.2f);
    w.run(4.0f);
    CHECK(w.speed() < 0.05f);
}

TEST_CASE("a dive goes where he looks and comes up again", "[swim]") {
    Pool w;
    w.in.crawl = true;
    w.run(1.5f);
    CHECK(w.eye() < -1.2f);
    w.in.crawl = false; w.in.fwd = true; w.p.pitch = -0.6f;
    const float before = w.eye();
    w.run(2.0f);
    CHECK(w.eye() < before);
    w.in.fwd = false; w.in.jump = true;
    w.run(4.0f);
    CHECK(std::abs(w.eye() - swim::kFloatEye) < 0.12f);
    w.in.jump = false; w.in.crawl = true; w.run(1.0f); w.in.crawl = false;
    w.run(8.0f);
    CHECK(std::abs(w.eye() - swim::kFloatEye) < 0.05f);
}

TEST_CASE("up over an edge: a jetty he can reach, not one he cannot, nothing in his way on it", "[swim]") {
    auto go = [](float top, bool jump, bool thing_on_it = false) {
        Pool w;
        w.boxes.push_back({ { -3.0f, -4.0f, -6.0f }, { 3.0f, top, -2.0f } });
        if (thing_on_it) w.boxes.push_back({ { -3.0f, top, -3.0f }, { 3.0f, top + 2.0f, -2.0f } });
        w.in.fwd = true;
        w.run(2.0f);
        if (jump) w.in.jump = true;
        glm::vec3 last = w.p.position;
        bool out = false;
        for (int i = 0; i < 480; ++i) {
            w.in.swim = !out;
            w.run(kDt * 1.5f);
            CHECK(glm::length(w.p.position - last) < 0.045f);      // (carried, never thrown: under 5.4 m/s)
            last = w.p.position;
            if (w.p.swim_out.seq && !w.p.swim_out.active) { out = true; break; }
        }
        if (out) CHECK(std::abs(w.p.position.y - Player::kHalfExtents.y - top) < 0.05f);
        return out;
    };
    CHECK(go(0.4f, false));
    CHECK(go(0.9f, false));
    CHECK(go(0.4f, true));
    CHECK_FALSE(go(1.6f, false));
    CHECK(go(1.6f, true));
    CHECK_FALSE(go(2.0f, true));
    CHECK_FALSE(go(0.4f, true, true));
}

TEST_CASE("fallen in and swimming on with a view a little down, he still comes up", "[swim]") {
    Pool w;
    w.p.position.y -= 2.0f;
    w.in.fwd = true; w.p.pitch = -0.12f;      // (7 degrees)
    w.run(12.0f);
    CHECK(std::abs(w.eye() - swim::kFloatEye) < 0.06f);
}
