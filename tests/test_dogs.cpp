// The dogs people walk (people/dogs.h) and their bodies (people/wild_rig.h).
#include <catch2/catch_test_macros.hpp>
#include "engine/vk_engine/people/dogs.h"
using namespace vibe;
using namespace vibe::dogs;
namespace wr = vibe::wild_rig;
static float level(float, float) { return 5.0f; }

TEST_CASE("A walked dog keeps beside its owner on a slack lead, and its paws stand still while they bear", "[dogs]") {
    Dog d; glm::vec3 at(0, 5, 0); float yaw = 0.3f; const float dt = 1.0f / 120.0f; const auto Q = wr::quad(npc::wild::Dog);
    glm::vec3 was[4]{}; bool had[4]{}; float slid = 0, gap = 0, low = 1, most = 0; int planted = 0;
    for (int i = 0; i < 120 * 40; ++i) {
        const float t = float(i) * dt; yaw += dt * 0.25f * std::sin(t * 0.3f); at += ahead(yaw) * (1.2f * dt); step(d, 77, at, yaw, 1.2f, dt, level);
        if (t < 4) continue;
        const auto m = wr::pose(d.a); const auto root = wr::root_of(d.a); const glm::vec3 hand = at + ahead(yaw) * 0.23f + glm::vec3(std::cos(yaw), 0, std::sin(yaw)) * 0.29f + glm::vec3(0, 0.85f, 0);
        most = std::max(most, glm::distance(hand, collar(d))); CHECK(glm::distance(d.a.at, at) < 1.1f); CHECK(glm::distance(d.a.at, at) > 0.35f);
        for (int j = 0; j < 4; ++j) {
            const glm::vec3 x((j & 1 ? 1.f : -1.f) * (j > 1 ? Q.hx : Q.fx), 0, 0); const glm::vec3* L = j > 1 ? Q.hind : Q.front; const int n = 7 + 4 * j;
            for (int q = 0; q < 3; ++q) gap = std::max(gap, glm::distance(wr::point(m[n + q], L[q + 1] + x), wr::point(m[n + q + 1], L[q + 1] + x)));
            const glm::vec3 p = wr::point(root * m[n + 3], L[3] + x); low = std::min(low, p.y - 5.0f);
            const bool ground = p.y - 5.0f < L[3].y * d.a.size + 0.0006f; if (ground && had[j]) { slid = std::max(slid, glm::distance(p, was[j]) / dt); ++planted; } had[j] = ground; was[j] = p;
        }
    }
    INFO("slid " << slid << " m/s, gap " << gap << ", lead " << most << ", low " << low);
    CHECK(planted > 3000); CHECK(slid < 0.25f); CHECK(gap < 0.006f); CHECK(low > -0.005f); CHECK(most < kLead);
}
TEST_CASE("A dog stops with its owner, turns with him, and starts afresh when he is somewhere else", "[dogs]") {
    Dog d; glm::vec3 at(0, 5, 0); float yaw = 0; const float dt = 1.0f / 60.0f; glm::vec3 p{};
    for (int i = 0; i < 60 * 60; ++i) {
        const float t = float(i) * dt, v = t < 10 || (t > 40 && t < 50) ? 1.2f : 0.0f; if (t > 45 && t < 46.5f) yaw += dt * 2.1f; at += ahead(yaw) * (v * dt); p = d.a.at; step(d, 5, at, yaw, v, dt, level);
        if (i > 2) CHECK(glm::distance(p, d.a.at) < 2.5f * dt + 1e-4f); CHECK(std::abs(d.a.turn) < 2.6f); if (t > 6) { CHECK(glm::distance(d.a.at, at) < 1.8f); CHECK(glm::distance(d.a.at, at) > 0.30f); }
    }
    at.x += 500; step(d, 5, at, yaw, 0, dt, level); CHECK(glm::distance(d.a.at, at) < 1.0f);
}
