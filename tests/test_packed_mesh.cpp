#include "engine/packed_mesh.h"

#include <catch2/catch_test_macros.hpp>

#include <cmath>
#include <cstring>
#include <random>

using vibe::PackedMesh;

namespace {
struct V { float p[3], n[3], uv[2]; };

void grid(int n, std::vector<V>& v, std::vector<uint32_t>& idx) {
    for (int z = 0; z <= n; ++z)
        for (int x = 0; x <= n; ++x) {
            const float h = 0.3f * std::sin(0.4f * float(x)) * std::cos(0.3f * float(z));
            v.push_back({ { 0.1f * float(x), h, 0.1f * float(z) }, { 0.0f, 1.0f, 0.0f }, { float(x), float(z) } });
        }
    for (int z = 0; z < n; ++z)
        for (int x = 0; x < n; ++x) {
            const uint32_t a = uint32_t(z * (n + 1) + x), b = a + 1, c = a + uint32_t(n) + 1, d = c + 1;
            idx.insert(idx.end(), { a, c, b, b, c, d });
        }
}

void same(const std::vector<V>& v, const std::vector<uint32_t>& idx) {
    PackedMesh m;
    m.pack(v, idx);
    CHECK(m.vertices() == v.size());
    CHECK(m.indices() == idx.size());
    std::vector<V> v2{ V{} };
    std::vector<uint32_t> i2{ 7u };
    m.unpack(v2, i2);
    REQUIRE(v2.size() == v.size());
    CHECK((v.empty() || std::memcmp(v2.data(), v.data(), v.size() * sizeof(V)) == 0));
    CHECK(i2 == idx);
}
}  // namespace

TEST_CASE("A packed mesh comes back bit for bit and is smaller", "[packed_mesh]") {
    std::vector<V> v;
    std::vector<uint32_t> idx;
    grid(80, v, idx);
    same(v, idx);
    PackedMesh m;
    m.pack(v, idx);
    CHECK(m.bytes() * 2 < v.size() * sizeof(V) + idx.size() * 4);
}

TEST_CASE("Triangles in any order, starting at any corner, keep their corners", "[packed_mesh]") {
    std::vector<V> v;
    std::vector<uint32_t> idx;
    grid(30, v, idx);
    std::mt19937 rng(5);
    std::vector<uint32_t> mixed;
    for (size_t t = 0; t < idx.size() / 3; ++t) {
        const size_t from = 3 * (rng() % (idx.size() / 3)), k = rng() % 3;
        for (size_t c = 0; c < 3; ++c) mixed.push_back(idx[from + (c + k) % 3]);
    }
    mixed.insert(mixed.end(), { 4u, 4u, 9u, 6u, 6u, 6u, 9u, 4u, 4u });      // (without area)
    same(v, mixed);
}

TEST_CASE("What the packer cannot take is kept as it is", "[packed_mesh]") {
    std::vector<V> v;
    std::vector<uint32_t> idx;
    grid(3, v, idx);
    same({}, {});
    same(v, {});
    idx.push_back(2u);                  // (no whole triangle)
    same(v, idx);
    idx.assign({ 0u, 1u, 500u });       // (a vertex that is not there)
    same(v, idx);
    v[1].p[0] = std::nanf(""); v[2].p[1] = -0.0f;
    same(v, { 0u, 1u, 2u });
}
