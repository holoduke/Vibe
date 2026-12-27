#include "game/rock_walk.h"
#include "game/slope_contact.h"
#include <catch2/catch_test_macros.hpp>
#include <cstdio>
#include <cstdlib>

using namespace vibe;

namespace {
// a rounded stone as a mesh: the part of an ellipsoid over (and a little under) the ground, `flat` > 1: a boxier shoulder
tricol::Mesh dome(glm::vec3 c, float r, float h, float power) {
    tricol::Mesh m; constexpr int N = 14, K = 7;
    const auto at = [&](int i, int k) { const float u = 6.2831853f * float(i) / N, v = 1.5707963f * float(k) / K;
        return c + glm::vec3(r * std::pow(std::cos(v), 1.0f / power) * std::cos(u), h * std::pow(std::sin(v), 1.0f / power), r * std::pow(std::cos(v), 1.0f / power) * std::sin(u)); };
    for (int i = 0; i < N; ++i) {
        const glm::vec3 dn(0, -0.6f, 0);
        m.add(at(i, 0) + dn, at(i, 0), at(i + 1, 0)); m.add(at(i, 0) + dn, at(i + 1, 0), at(i + 1, 0) + dn);
        for (int k = 0; k < K; ++k) { m.add(at(i, k), at(i, k + 1), at(i + 1, k)); m.add(at(i + 1, k), at(i, k + 1), at(i + 1, k + 1)); }
    }
    m.build(); return m;
}
// marches a walker up a slope (tangent `grade`) over what lies at x = 0; how far past it he is after `secs`, and how he moved aside
struct March { float x = 0, z = 0, slowest = 9, lift = 0; };
March march(const std::vector<const tricol::Mesh*>& rocks, const std::vector<tricol::Round>& rounds, float grade, float aside, bool run) {
    const auto ground = [&](float x, float) { return grade * x; };
    game::Player p; const float half = 0.9f, dt = 1.0f / 120.0f;
    p.position = { -2.5f, ground(-2.5f, 0) + half, aside }; p.on_ground = true; p.yaw = 1.5707963f;      // (facing +x)
    game::PlayerInput in; in.fwd = true; in.sprint = run;
    March out;
    for (int i = 0; i < 120 * 4 && p.position.x < 2.0f; ++i) {
        const bool was = p.on_ground; const glm::vec3 before = p.position;
        game::update_player(p, in, {}, dt, 0);
        const float h = ground(p.position.x, p.position.z), feet = p.position.y - half; const glm::vec3 n = glm::normalize(glm::vec3(-grade, 1, 0));
        const bool walkable = n.y > 0.55f;
        if (feet < h) { p.position.y = h + half; p.velocity.y = std::max(p.velocity.y, 0.0f); if (walkable) p.on_ground = true; }
        else if (walkable && was && !p.on_ground && p.velocity.y <= 0.5f && feet - h < 0.45f) { p.position.y = h + half; p.velocity.y = 0; p.on_ground = true; }
        const float y0 = p.position.y; game::rock_walk::step(p, rocks, rounds, was, false, game::rock_walk::kStepUp + game::rock_walk::uphill(p, before, ground)); out.lift = std::max(out.lift, p.position.y - y0);
        if (i > 60) out.slowest = std::min(out.slowest, (p.position.x - before.x) / dt);
    }
    out.x = p.position.x; out.z = p.position.z - aside; return out;
}
}

TEST_CASE("a walker goes over knee-low stones, on the level and uphill", "[movement][rockwalk]") {
    const bool tell = std::getenv("VIBE_TEST_TELL") != nullptr; int stopped = 0, all = 0;
    for (float grade : { 0.0f, 0.3f, 0.6f, 0.9f }) for (float h : { 0.2f, 0.3f, 0.4f, 0.46f }) for (float r : { 0.2f, 0.35f, 0.6f, 1.0f })
        for (float aside : { 0.0f, 0.15f, 0.3f }) for (bool run : { false, true }) for (int kind = 0; kind < 3; ++kind) {
            const March free = march({}, {}, grade, aside, run); if (free.x < 1.9f) continue;
            // (how high its downhill side stands out of the ground: past a step it is a wall, and may be walked round)
            float out = 0; for (float x = -r; x <= 0; x += 0.02f) out = std::max(out, h * std::sqrt(std::max(0.0f, 1 - x * x / (r * r))) - grade * x);
            if (out > 0.50f + 0.35f * grade || (grade > 0.8f && h > 0.42f)) continue;
            March m;
            if (kind == 0) { const tricol::Round o = tricol::round_in_box({ -r, -1, -r }, { r, h, r }); m = march({}, { o }, grade, aside, run); }
            else { const tricol::Mesh d = dome({ 0, 0, 0 }, r, h, kind == 1 ? 1.0f : 3.0f); m = march({ &d }, {}, grade, aside, run); }
            ++all; const bool bad = m.x < 1.9f; CHECK(m.lift < 1.0f); stopped += bad;
            if (tell && (bad || m.slowest < 0.4f * free.slowest || std::abs(m.z) > 0.12f)) std::printf("kind %d grade %.1f h %.2f r %.2f aside %.2f run %d: x %.2f, aside %.2f, slowest %.2f of %.2f%s\n", kind, double(grade), double(h), double(r), double(aside), int(run), double(m.x), double(m.z), double(m.slowest), double(free.slowest), bad ? "  STOPPED" : "");
        }
    if (tell) std::printf("%d of %d stopped\n", stopped, all);
    CHECK(all > 300); CHECK(stopped == 0);
}

TEST_CASE("one can walk into the old shed", "[movement][rockwalk][shed]") {
    // the door's leaf stood in its own doorway: 47 cm were left for a body of 60 (2026-12-24)
    std::FILE* f = std::fopen(VIBE_SOURCE_DIR "/levels/city/places/old_shed/old_shed.col", "r"); REQUIRE(f);
    std::vector<collision::AABB> boxes; char line[256]; glm::vec3 a, b;
    while (std::fgets(line, sizeof line, f)) if (std::sscanf(line, "box %f %f %f %f %f %f", &a.x, &a.y, &a.z, &b.x, &b.y, &b.z) == 6) boxes.push_back({ a, b });
    std::fclose(f); REQUIRE(boxes.size() > 10);
    for (float yard : { -0.15f, -0.30f, -0.50f }) for (float x : { -0.62f, -0.50f, -0.40f }) {      // (the ground before the step; where he comes from)
        game::Player p; p.position = { x, yard + 0.9f, -5.0f }; p.on_ground = true; p.yaw = 3.14159265f;      // (facing +z)
        game::PlayerInput in; in.fwd = true;
        for (int i = 0; i < 240; ++i) {
            const bool was = p.on_ground; game::update_player(p, in, boxes, 1.0f / 120.0f, boxes.size());
            if (p.position.y - 0.9f < yard || (was && !p.on_ground && p.velocity.y <= 0.0f && p.position.y - 0.9f - yard < 0.45f && p.position.z < -2.2f)) { p.position.y = yard + 0.9f; p.velocity.y = 0; p.on_ground = true; }
        }
        INFO("yard " << yard << " from x " << x << ": ends at " << p.position.x << " " << p.position.y << " " << p.position.z);
        CHECK(p.position.z > -1.2f); CHECK(p.position.y > 0.85f);
    }
}
