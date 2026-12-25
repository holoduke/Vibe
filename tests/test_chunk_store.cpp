#include <catch2/catch_test_macros.hpp>
#include <catch2/catch_approx.hpp>

#include "engine/chunk_store.h"

#include <cmath>
#include <cstring>
#include <filesystem>
#include <fstream>

using namespace vibe;
namespace fs = std::filesystem;

namespace {
void hilly(int n, float seed, std::vector<Vertex>& v, std::vector<uint32_t>& idx) {
    v.clear(); idx.clear();
    for (int z = 0; z <= n; ++z) for (int x = 0; x <= n; ++x) {
        Vertex p{};
        p.position = glm::vec3(x * 0.2f, std::sin(x * 0.31f + seed) * std::cos(z * 0.23f) * 0.5f, z * 0.2f);
        p.normal = glm::vec3(0, 1, 0); p.uv = glm::vec2(x, z) * 0.1f;
        v.push_back(p);
    }
    for (int z = 0; z < n; ++z) for (int x = 0; x < n; ++x) {
        const uint32_t a = uint32_t(z * (n + 1) + x), b = a + 1, c = a + uint32_t(n) + 1, d = c + 1;
        for (uint32_t i : { a, c, b, b, c, d }) idx.push_back(i);
    }
}
}  // namespace

TEST_CASE("blocks come back from the chunk store tier by tier", "[chunks]") {
    std::vector<Vertex> v[3]; std::vector<uint32_t> ix[3]; MeshLods L[3];
    std::vector<chunks::Source> src;
    for (int i = 0; i < 3; ++i) {
        hilly(i == 2 ? 8 : 60, float(i), v[i], ix[i]);
        L[i] = build_mesh_lods(v[i].data(), v[i].size(), ix[i].data(), ix[i].size());
        src.push_back({ v[i].data(), v[i].size(), ix[i].data(), ix[i].size(), &L[i] });
    }
    const std::string dir = (fs::temp_directory_path() / "vibe_test_chunks").string();
    std::error_code ec; fs::remove_all(dir, ec);
    chunks::Store S;
    REQUIRE(chunks::open_or_make(dir, "place_main", src, S));
    REQUIRE(S.chunks.size() == 3);
    CHECK(S.chunks[0].tiers >= 2);
    CHECK(S.chunks[2].tiers == 0);                                        // 128 triangles: whole always
    for (int i = 0; i < 2; ++i) {
        uint32_t last = ~0u;
        for (int t = 0; t < S.chunks[size_t(i)].tiers; ++t) {
            chunks::Arrays a, b;
            REQUIRE(S.read(i, t, a));
            REQUIRE(chunks::make_tier(src[size_t(i)], t, b));
            REQUIRE(a.verts.size() == b.verts.size());
            CHECK(std::memcmp(a.verts.data(), b.verts.data(), a.verts.size() * sizeof(Vertex)) == 0);
            REQUIRE(a.idx.size() == b.idx.size());
            // (a triangle may begin at another of its corners: the same surface)
            bool same = true;
            for (size_t k = 0; k + 2 < a.idx.size(); k += 3) {
                const uint32_t* p = &a.idx[k]; const uint32_t* q = &b.idx[k];
                bool one = false;
                for (int r = 0; r < 3; ++r) one = one || (p[0] == q[r] && p[1] == q[(r + 1) % 3] && p[2] == q[(r + 2) % 3]);
                same = same && one;
            }
            CHECK(same);
            CHECK(a.lods.levels == b.lods.levels);
            for (uint32_t k : a.lods.indices) if (k >= a.verts.size()) { FAIL("an index beyond the corners"); }
            CHECK(a.idx.size() <= ix[i].size() >> (2 * t));
            CHECK(a.verts.size() < last);
            last = uint32_t(a.verts.size());
        }
    }
    // the same model: the same file; another model: a new one, and the old one is gone
    chunks::Store S2;
    REQUIRE(chunks::open_or_make(dir, "place_main", src, S2));
    CHECK(S2.path == S.path);
    v[0][5].position.y += 0.01f;
    REQUIRE(chunks::open_or_make(dir, "place_main", src, S2));
    CHECK(S2.path != S.path);
    CHECK_FALSE(fs::exists(S.path));
    // a file cut short is made again, not trusted
    fs::resize_file(S2.path, fs::file_size(S2.path) / 2);
    chunks::Arrays a;
    CHECK_FALSE(S2.read(1, 0, a));
    chunks::Store S3;
    REQUIRE(chunks::open_or_make(dir, "place_main", src, S3));
    CHECK(S3.read(1, 0, a));
    fs::remove_all(dir, ec);
}

TEST_CASE("a block's tier follows the level it is drawn at, without going back and forth", "[chunks]") {
    chunks::Chunk c; c.tiers = 3; c.tier[0].first = -1; c.tier[1].first = 2; c.tier[2].first = 4;
    CHECK(chunks::wanted(c, -1, -1, -1) == 0);
    CHECK(chunks::wanted(c, -1, 3, 1) == 1);
    CHECK(chunks::wanted(c, 0, 3, 1) == 0);         // whole, and at half the distance it would be needed whole: stays
    CHECK(chunks::wanted(c, 0, 3, 2) == 1);
    CHECK(chunks::wanted(c, 2, 3, 2) == 1);         // coming near
    CHECK(chunks::wanted(c, 2, -1, -1) == 0);
    CHECK(chunks::wanted(c, 1, 7, 6) == 2);
}

TEST_CASE("a plan without a file is the table the file would have", "[chunks]") {
    std::vector<Vertex> v; std::vector<uint32_t> ix;
    hilly(60, 1.0f, v, ix);
    const MeshLods L = build_mesh_lods(v.data(), v.size(), ix.data(), ix.size());
    const chunks::Source s{ v.data(), v.size(), ix.data(), ix.size(), &L };
    const std::string dir = (fs::temp_directory_path() / "vibe_test_chunk_plan").string();
    std::error_code ec; fs::remove_all(dir, ec);
    chunks::Store S;
    REQUIRE(chunks::open_or_make(dir, "one", { s }, S));
    const chunks::Chunk &a = S.chunks[0], b = chunks::plan(s);
    REQUIRE(a.tiers == b.tiers);
    CHECK(a.whole == b.whole);
    for (int t = 0; t < a.tiers; ++t) CHECK(a.tier[t].first == b.tier[t].first);
    fs::remove_all(dir, ec);
}
