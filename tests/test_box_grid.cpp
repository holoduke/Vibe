#include <catch2/catch_test_macros.hpp>
#include <glm/glm.hpp>
#include <random>
#include "engine/box_grid.h"
namespace { struct B { glm::vec3 min, max; int id; }; }
TEST_CASE("the grid finds the same boxes as reading them all", "[boxgrid]") {
    std::mt19937 rng(5); std::uniform_real_distribution<float> at(-900.0f, 900.0f), size(0.1f, 60.0f), u(0.0f, 1.0f);
    vibe::BoxGrid<B> grid; std::vector<B> all;
    for (int i = 0; i < 3000; ++i) {
        const glm::vec3 a(at(rng), 0.0f, at(rng)), s(u(rng) < 0.9f ? size(rng) * 0.1f : size(rng) * 8.0f, 2.0f, size(rng) * 0.2f);
        all.push_back({ a, a + s, i }); grid.add(all.back());
    }
    grid.add({ glm::vec3(-5000.0f), glm::vec3(5000.0f), -1 });      // (the ground: not kept)
    CHECK(grid.size() == 3000);
    for (int q = 0; q < 400; ++q) {
        const float x = at(rng), z = at(rng), r = q % 8 ? 2.0f : 150.0f;
        std::vector<int> want, got;
        for (const B& b : all) if (b.max.x >= x - r && b.min.x <= x + r && b.max.z >= z - r && b.min.z <= z + r) want.push_back(b.id);
        grid.visit(x - r, z - r, x + r, z + r, [&](const B& b) { got.push_back(b.id); return false; });
        std::sort(got.begin(), got.end());
        CHECK(got == want);
    }
    int seen = 0;
    CHECK(grid.visit(-900.0f, -900.0f, 900.0f, 900.0f, [&](const B&) { return ++seen == 3; }));
    CHECK(seen == 3);
    grid.clear();
    CHECK_FALSE(grid.visit(-900.0f, -900.0f, 900.0f, 900.0f, [](const B&) { return true; }));
}
