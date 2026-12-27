// The lamp posts of the places (engine/place_poles.h): found by their light and their box, taken out of the model whole.
#include <catch2/catch_test_macros.hpp>
#include "engine/place_poles.h"
#include "engine/prop_break.h"

#include <filesystem>
#include <set>

using namespace vibe;

namespace {
void box(game::LevelMesh& m, glm::vec3 a, glm::vec3 b) {
    const uint32_t o = uint32_t(m.verts.size());
    for (int i = 0; i < 8; ++i) m.verts.push_back({ { i & 1 ? b.x : a.x, i & 2 ? b.y : a.y, i & 4 ? b.z : a.z }, { 0, 1, 0 }, 0, 0 });
    for (uint32_t k : { 0u,1u,3u, 0u,3u,2u, 4u,6u,7u, 4u,7u,5u, 0u,4u,5u, 0u,5u,1u, 2u,3u,7u, 2u,7u,6u, 0u,2u,6u, 0u,6u,4u, 1u,5u,7u, 1u,7u,3u }) m.idx.push_back(o + k);
    m.bmin = glm::min(m.bmin, a); m.bmax = glm::max(m.bmax, b);
}
struct G { std::string name; game::LevelMesh mesh; };
}

TEST_CASE("place poles: a post is found by its box and its light", "[poles]") {
    const std::vector<collision::AABB> cols = { { { -0.1f, 0, -0.1f }, { 0.1f, 6, 0.1f } },          // a lamp post
                                                { { 9.9f, 0, -0.1f }, { 10.1f, 6, 0.1f } },          // no light by it: a flag pole
                                                { { 20, 0, 0 }, { 24, 6, 0.3f } },                   // a wall with a lamp on it
                                                { { 29.9f, 0, -0.1f }, { 30.1f, 2.5f, 0.1f } } };    // too low
    const std::vector<glm::vec3> lights = { { 1.5f, 5.8f, 0 }, { 22, 5, 0.5f }, { 30, 2.4f, 0 } };
    const auto p = place_poles::find(cols, lights);
    REQUIRE(p.size() == 1);
    CHECK(p[0].box == 0);
    REQUIRE(p[0].lights.size() == 1);
    CHECK(p[0].lights[0] == 0);
}

TEST_CASE("place poles: shaft, arm and lamp leave the model, the kerb and the bench stay", "[poles]") {
    std::vector<G> g(2);
    g[0].name = "steel"; g[1].name = "lamp";
    box(g[0].mesh, { -0.07f, 0, -0.07f }, { 0.07f, 6, 0.07f });          // shaft
    box(g[0].mesh, { 0.05f, 5.9f, -0.03f }, { 1.5f, 5.98f, 0.03f });     // arm
    box(g[0].mesh, { 0.08f, 0, -0.5f }, { 1.6f, 0.5f, 0.5f });           // a bench against it
    box(g[0].mesh, { -30, -0.2f, -30 }, { 30, 0.0f, 30 });               // the paving
    box(g[1].mesh, { 1.2f, 5.8f, -0.1f }, { 1.7f, 5.9f, 0.1f });         // its lamp
    box(g[1].mesh, { 40, 5.8f, -0.1f }, { 40.5f, 5.9f, 0.1f });          // another's
    const auto poles = place_poles::find({ { { -0.1f, 0, -0.1f }, { 0.1f, 6, 0.1f } } }, { { 1.45f, 5.8f, 0 } });
    REQUIRE(poles.size() == 1);
    const auto parts = place_poles::split(g, poles);
    REQUIRE(parts.size() == 2);
    size_t tris = 0;
    for (const auto& p : parts) { CHECK(p.pole == 0); tris += p.mesh.idx.size() / 3; }
    CHECK(tris == 36);
    CHECK(g[0].mesh.idx.size() / 3 == 24);
    CHECK(g[0].mesh.verts.size() == 16);
    CHECK(g[1].mesh.idx.size() / 3 == 12);
}

TEST_CASE("place poles: every place has ids of its own", "[poles]") {
    std::set<uint32_t> seen;
    size_t n = 0;
    for (const auto& e : std::filesystem::directory_iterator("levels/city/places")) {
        if (!e.is_directory()) continue;
        ++n;
        const uint32_t id = place_poles::id(e.path().filename().string(), 0);
        CHECK(prop_break::source_of(id) == prop_break::Source::PlacePole);
        CHECK(prop_break::known_source(prop_break::source_of(id)));
        CHECK(seen.insert(id).second);
    }
    CHECK(n > 20);
}
