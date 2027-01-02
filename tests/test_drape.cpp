// engine/drape.h: the net the simulated clothes are made of - from a small cloth made here, and from every cooked body there is.
#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>

#include "engine/drape.h"

#include <cmath>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <map>
#include <set>

#include <glm/gtc/packing.hpp>

using namespace vibe;

namespace {
struct V { float p[3], n[3], uv[2]; uint8_t b[4], w[4]; };
static_assert(sizeof(V) == 40);

// a sheet of n x n places in the plane z = at, `region` (18: a top); with `twins` every triangle has corners of its own
struct File {
    std::vector<V> v;
    std::vector<uint32_t> i;
    std::vector<uint8_t> room;
    void sheet(int n, float at, float region, uint8_t in, uint8_t out, bool twins, float from = 0.0f, float step = 0.02f) {
        const uint32_t base = uint32_t(v.size());
        auto make = [&](int x, int y) { return V{ { from + float(x) * step, 1.0f + float(y) * step, at }, { 0, 0, 1 }, { region * 4.0f + 0.5f, 0.5f }, { 4, 0, 0, 0 }, { 255, 0, 0, 0 } }; };
        auto add = [&](const V& q) { v.push_back(q); room.push_back(in); room.push_back(out); return uint32_t(v.size() - 1); };
        if (!twins) for (int y = 0; y < n; ++y) for (int x = 0; x < n; ++x) add(make(x, y));
        for (int y = 0; y + 1 < n; ++y) for (int x = 0; x + 1 < n; ++x) {
            const int c[6][2] = { { x, y }, { x + 1, y }, { x + 1, y + 1 }, { x, y }, { x + 1, y + 1 }, { x, y + 1 } };
            for (const auto& q : c) i.push_back(twins ? add(make(q[0], q[1])) : base + uint32_t(q[1] * n + q[0]));
        }
    }
    std::vector<uint8_t> bytes() const {
        const char* names[6] = { "Root", "LeftForeArm", "RightHand", "lowerarm_twist_01_r", "Spine2", "metacarpal_l" };
        std::vector<uint8_t> o(16 + 6 * 60);
        const uint32_t h[3] = { 6, uint32_t(v.size()), uint32_t(i.size()) };
        std::memcpy(o.data(), "QCH1", 4); std::memcpy(o.data() + 4, h, 12);
        for (size_t k = 0; k < 6; ++k) std::memcpy(o.data() + 16 + k * 60, names[k], std::strlen(names[k]));
        const auto* a = reinterpret_cast<const uint8_t*>(v.data()); o.insert(o.end(), a, a + v.size() * sizeof(V));
        const auto* b = reinterpret_cast<const uint8_t*>(i.data()); o.insert(o.end(), b, b + i.size() * 4);
        return o;
    }
};
uint32_t kind(const drape::Particle& p) { return (p.how >> 8) & 15u; }
uint32_t count(const drape::Particle& p) { return p.how & 255u; }

// every particle's triangles by its ring (a flag: it and the next one)
glm::vec3 ring_normal(const drape::Net& n, uint32_t i) {
    const auto at = [&](uint32_t j) { return glm::vec3(n.particles[j].rest[0], n.particles[j].rest[1], n.particles[j].rest[2]); };
    glm::vec3 s(0.0f);
    const uint32_t c = count(n.particles[i]);
    for (uint32_t k = 0; k < c; ++k) {
        const uint16_t a = n.ring[size_t(i) * drape::kRing + k], b = n.ring[size_t(i) * drape::kRing + (k + 1 < c ? k + 1 : 0)];
        if (a & 0x8000) s += glm::cross(at(a & 0x7FFFu) - at(i), at(b & 0x7FFFu) - at(i));
    }
    return s;
}
} // namespace

TEST_CASE("drape: a seam's twins are one particle, its neighbours lie in order round it", "[drape]") {
    for (const bool twins : { false, true }) {
        File f;
        f.sheet(5, 0.0f, 18, 40, 60, twins);
        drape::Net n;
        REQUIRE(drape::build(f.bytes(), 0.9f, f.room, n));
        REQUIRE(n.particles.size() == 25);
        CHECK(n.free == 25);
        for (const uint16_t o : n.of) CHECK(o != 0);
        for (uint32_t i = 0; i < 25; ++i) {
            const auto& p = n.particles[i];
            const uint32_t c = count(p);
            std::set<uint16_t> own;
            uint32_t tri = 0;
            for (uint32_t k = 0; k < c; ++k) { own.insert(n.ring[i * drape::kRing + k] & 0x7FFF); tri += n.ring[i * drape::kRing + k] >> 15; }
            CHECK(own.size() == c);                    // nobody twice
            CHECK(!own.count(uint16_t(i)));
            const int x = int(std::lround(p.rest[0] / 0.018f)), y = int(std::lround((p.rest[1] - 0.9f) / 0.018f));
            const bool inner = x > 0 && x < 4 && y > 0 && y < 4;
            if (inner) { CHECK(c == 6); CHECK(tri == 6); } else CHECK(tri == c - 1);      // (round, or from edge to edge)
            CHECK(glm::normalize(ring_normal(n, i)).z > 0.999f);
            const glm::vec2 room = glm::unpackHalf2x16(p.room);
            CHECK(std::abs(room.x - 0.009f) < 1e-4f);
            CHECK(std::abs(room.y - 0.0135f) < 1e-4f);
        }
    }
}

TEST_CASE("drape: a button goes along with the cloth under it, what has none stays; other cloth and skin are left out", "[drape]") {
    File f;
    f.sheet(6, 0.0f, 18, 40, 60, false);
    f.sheet(2, 0.002f, 18, 254, 0, false, 0.045f, 0.01f);      // on it
    f.sheet(2, 0.0f, 18, 254, 0, false, 3.0f);                 // far from everything
    f.sheet(2, 0.0f, 19, 255, 255, false, 0.3f);               // as it is skinned
    f.sheet(2, 0.0f, 17, 255, 255, false, 0.6f);               // skin
    drape::Net n;
    REQUIRE(drape::build(f.bytes(), 1.0f, f.room, n));
    CHECK(n.free == 36);
    CHECK(n.along == 4);
    CHECK(n.fixed == 8);
    for (size_t v = f.v.size() - 4; v < f.v.size(); ++v) CHECK(n.of[v] == 0);
    for (uint32_t i = 0; i < n.particles.size(); ++i) {
        if (kind(n.particles[i]) != drape::Along) continue;
        uint32_t sum = 0;
        for (uint32_t k = 0; k < 3; ++k) {
            const uint16_t h = n.ring[i * drape::kRing + k];
            CHECK(kind(n.particles[h]) == drape::Free);
            CHECK(std::abs(n.particles[h].rest[0] - n.particles[i].rest[0]) < 0.03f);
            sum += n.ring[i * drape::kRing + 3 + k];
        }
        CHECK(std::abs(int(sum) - 65535) <= 2);
    }
}

TEST_CASE("drape: the edge of one piece goes along with the other piece it lies on, a loose hem does not", "[drape]") {
    File f;
    f.sheet(8, 0.0f, 18, 40, 60, false);                       // the body of a jumper: 64 places, 2 cm apart
    f.sheet(4, 0.004f, 18, 40, 60, false, 0.035f, 0.01f);      // a small piece on it, 4 mm off: its 12 edge places are sewn, its 4 inner ones free
    f.sheet(4, 0.025f, 18, 40, 60, false, 0.035f, 0.01f);      // a loose one over that
    drape::Net n;
    REQUIRE(drape::build(f.bytes(), 1.0f, f.room, n));
    CHECK(n.sewn == 12);
    CHECK(n.along == 12);
    CHECK(n.free == 64 + 4 + 16);
    for (size_t i = 0; i < n.particles.size(); ++i) {
        const auto& p = n.particles[i];
        if (((p.how >> 8) & 15u) != drape::Along) continue;
        glm::vec3 at(0.0f);
        float sum = 0.0f;
        for (int k = 0; k < 3; ++k) {
            const auto& h = n.particles[n.ring[i * drape::kRing + size_t(k)]];
            CHECK(((h.how >> 8) & 15u) == drape::Free);        // (never on something that itself goes along)
            const float s = float(n.ring[i * drape::kRing + 3 + size_t(k)]) / 65535.0f;
            at += glm::vec3(h.rest[0], h.rest[1], h.rest[2]) * s; sum += s;
        }
        CHECK_THAT(sum, Catch::Matchers::WithinAbs(1.0, 1e-3));
        CHECK_THAT(glm::distance(at, glm::vec3(p.rest[0], p.rest[1], p.rest[2])), Catch::Matchers::WithinAbs(0.004, 2e-4));
    }
}

TEST_CASE("drape: a file that is not whole, or a room for another one, gives nothing", "[drape]") {
    File f;
    f.sheet(4, 0.0f, 18, 40, 60, false);
    drape::Net n;
    auto b = f.bytes();
    std::vector<uint8_t> less(f.room.begin(), f.room.end() - 2), cut(b.begin(), b.end() - 1);
    CHECK_FALSE(drape::build(b, 1.0f, less, n));
    CHECK_FALSE(drape::build(cut, 1.0f, f.room, n));
    CHECK_FALSE(drape::build({}, 1.0f, {}, n));
    b[b.size() - 1] = 255;                                     // an index past the end
    CHECK_FALSE(drape::build(b, 1.0f, f.room, n));
}

TEST_CASE("drape: every cooked body's clothes have their room, fit the card and face outward", "[drape][cast]") {
    namespace fs = std::filesystem;
    const fs::path dir = "assets/people_mh";
    if (!fs::exists(dir / "cloth.room")) SKIP("no cast here");
    const auto read = [](const fs::path& p) { std::ifstream f(p, std::ios::binary); return std::vector<uint8_t>(std::istreambuf_iterator<char>(f), {}); };
    const auto room = read(dir / "cloth.room");
    size_t bodies = 0, free = 0, all = 0;
    for (const auto& e : fs::directory_iterator(dir)) {
        const std::string name = e.path().filename().string();
        if (!name.starts_with("mh_") || !name.ends_with("_lod0.qchar") || name.find("_body") == name.npos || name.find("_body_fp") != name.npos) continue;
        INFO(name);
        const auto q = read(e.path());
        uint32_t nv = 0;
        std::memcpy(&nv, q.data() + 8, 4);
        const auto r = drape::room_of(room, std::string_view(name).substr(3, name.size() - 14), nv);
        REQUIRE(!r.empty());                                   // (cooked again? tools/character/cloth_room.py)
        drape::Net n;
        REQUIRE(drape::build(q, 0.904f, r, n));
        ++bodies; free += n.free; all += n.particles.size();
        uint32_t wrong = 0, seen = 0;
        for (uint32_t i = 0; i < n.particles.size(); ++i) {
            const auto& p = n.particles[i];
            const glm::vec2 room2 = glm::unpackHalf2x16(p.room);
            CHECK((room2.x >= 0.0f && room2.x < 0.061f && room2.y >= 0.0f && room2.y < 0.031f));
            if (kind(p) != drape::Free) continue;
            const glm::vec3 s = ring_normal(n, i);
            if (glm::length(s) < 1e-7f) continue;
            ++seen;
            wrong += glm::dot(glm::normalize(s), glm::vec3(p.normal[0], p.normal[1], p.normal[2])) < 0.0f;
        }
        CHECK(wrong * 20 < seen);                             // (at a folded hem there is no one side)
    }
    CHECK(bodies > 100);
    CHECK(free * 2 > all);
}
