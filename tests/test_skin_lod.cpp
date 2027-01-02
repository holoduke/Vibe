// The people's levels of detail (src/engine/skin_lod.h).
#include <cstdlib>
#include <map>
#include <catch2/catch_test_macros.hpp>

#include "engine/skin_data.h"
#include "engine/skin_lod.h"

#include <glm/geometric.hpp>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <string>

using namespace vibe;

namespace {
struct M { std::vector<Vertex> v; std::vector<uint32_t> i; };
// A tube with a seam: one half of it skin (region 17), the other a shirt (region 18), the seam's points twice.
M tube(int round, int up) {
    M m;
    for (int half = 0; half < 2; ++half) {
        const uint32_t base = uint32_t(m.v.size());
        for (int y = 0; y <= up; ++y) for (int x = 0; x <= round; ++x) {
            const float a = 3.14159265f * (float(half) + float(x) / float(round)), h = 1.8f * float(y) / float(up), r = 0.2f + 0.03f * std::sin(6.0f * h);
            m.v.push_back({ { r * std::cos(a), h, r * std::sin(a) }, { std::cos(a), 0.0f, std::sin(a) }, { 4.0f * float(17 + half) + float(x) / float(round), h / 1.8f } });
        }
        for (int y = 0; y < up; ++y) for (int x = 0; x < round; ++x) {
            const uint32_t p = base + uint32_t(y * (round + 1) + x), q = p + uint32_t(round + 1);
            for (uint32_t k : { p, p + 1, q, q, p + 1, q + 1 }) m.i.push_back(k);
        }
    }
    return m;
}
// Hair: loose cards hanging from a head, each bent, three points wide.
void cards(M& m, int n, float x0) {
    for (int c = 0; c < n; ++c) {
        const uint32_t base = uint32_t(m.v.size()); const float a = 6.2831853f * float(c) / float(n);
        for (int y = 0; y <= 12; ++y) for (int x = 0; x < 3; ++x) {
            const float t = float(y) / 12.0f, r = 0.10f + 0.05f * std::sin(2.5f * t);
            const glm::vec3 out(std::cos(a), 0.0f, std::sin(a)), side(-out.z, 0.0f, out.x);
            m.v.push_back({ glm::vec3(x0, 1.7f - 0.3f * t, 0.0f) + out * r + side * (0.006f * float(x - 1)), out, { 80.0f + 0.5f * float(x), t } });
        }
        for (int y = 0; y < 12; ++y) for (int x = 0; x < 2; ++x) {
            const uint32_t p = base + uint32_t(y * 3 + x), q = p + 3;
            for (uint32_t k : { p, p + 1, q, q, p + 1, q + 1 }) m.i.push_back(k);
        }
    }
}
double area(const M& m, const uint32_t* i, size_t n) {
    double a = 0.0;
    for (size_t t = 0; t + 2 < n; t += 3) a += 0.5 * double(glm::length(glm::cross(m.v[i[t + 1]].position - m.v[i[t]].position, m.v[i[t + 2]].position - m.v[i[t]].position)));
    return a;
}
}  // namespace

TEST_CASE("skin lod: halves step by step, never a triangle from one picture into another", "[skinlod]") {
    const M m = tube(40, 80);
    const skinlod::Lods L = skinlod::build(m.v.data(), m.v.size(), m.i.data(), m.i.size(), m.i.size());
    REQUIRE(L.levels >= 3);
    uint32_t prev = uint32_t(m.i.size()); float e = 0.0f;
    for (int k = 0; k < L.levels; ++k) {
        CHECK(L.count[k] < prev); CHECK(L.before[k] == L.count[k]); CHECK(L.error[k] >= e); CHECK(L.error[k] < 0.2f);
        for (uint32_t t = 0; t < L.count[k]; t += 3) {
            const uint32_t* i = L.indices.data() + L.first[k] + t;
            CHECK(std::floor(m.v[i[0]].uv.x / 4.0f + 0.01f) == std::floor(m.v[i[1]].uv.x / 4.0f + 0.01f));
            CHECK(std::floor(m.v[i[0]].uv.x / 4.0f + 0.01f) == std::floor(m.v[i[2]].uv.x / 4.0f + 0.01f));
        }
        prev = L.count[k]; e = L.error[k];
    }
    CHECK(skinlod::pick(L.error, L.levels, 1e6f) == -1);                  // (a nose away)
    CHECK(skinlod::pick(L.error, L.levels, 0.01f) == L.levels - 1);       // (a speck)
    int was = -1;
    for (float px = 2000.0f; px > 1.0f; px *= 0.9f) { const int k = skinlod::pick(L.error, L.levels, px); CHECK(k >= was); was = k; }
}

TEST_CASE("skin lod: hair keeps its cover, and the beard stays behind the hair of the head", "[skinlod]") {
    M m; cards(m, 160, 0.0f);
    const size_t split = m.i.size(); const uint32_t first_beard = uint32_t(m.v.size());
    cards(m, 40, 2.0f);
    const skinlod::Lods L = skinlod::build(m.v.data(), m.v.size(), m.i.data(), m.i.size(), split);
    REQUIRE(L.levels >= 1);
    for (int k = 0; k < L.levels; ++k) {
        const uint32_t* i = L.indices.data() + L.first[k];
        CHECK(std::all_of(i, i + L.before[k], [&](uint32_t x) { return x < first_beard; }));
        CHECK(std::all_of(i + L.before[k], i + L.count[k], [&](uint32_t x) { return x >= first_beard; }));
        CHECK(area(m, i, L.before[k]) > 0.88 * area(m, m.i.data(), split));
        CHECK(area(m, i + L.before[k], L.count[k] - L.before[k]) > 0.88 * area(m, m.i.data() + split, m.i.size() - split));
    }
}

TEST_CASE("skin lod: short hair - one strip in two, in four, in eight, each larger, over the same place", "[skinlod]") {
    M m; uint32_t seed = 5u; const auto r = [&] { seed = seed * 1664525u + 1013904223u; return float(seed >> 8) / 16777216.0f; };
    const auto strip = [&](float x0, float y) {
        const float a = 6.2831853f * r(); const glm::vec3 p(x0 + 0.1f * std::cos(a), y + 0.1f * r(), 0.1f * std::sin(a)), s(-0.004f * std::sin(a), 0.0f, 0.004f * std::cos(a)), d(0.0f, 0.005f, 0.0f); const uint32_t b = uint32_t(m.v.size());
        for (const glm::vec3& q : { p - s - d, p + s - d, p - s + d, p + s + d }) m.v.push_back({ q, { 0, 1, 0 }, { 80.5f, 0.5f } });
        for (uint32_t k : { b, b + 1, b + 2, b + 2, b + 1, b + 3 }) m.i.push_back(k);
    };
    for (int i = 0; i < 3000; ++i) strip(0.0f, 1.7f);
    const size_t split = m.i.size(); for (int i = 0; i < 400; ++i) strip(3.0f, 1.5f);
    const skinlod::Lods L = skinlod::build(m.v.data(), m.v.size(), m.i.data(), m.i.size(), split);
    REQUIRE(L.levels == 3); REQUIRE(L.copy_of.size() == L.copy_at.size());
    M all = m; for (size_t i = 0; i < L.copy_of.size(); ++i) { Vertex v = m.v[L.copy_of[i]]; v.position = L.copy_at[i]; all.v.push_back(v); }
    const double whole = area(m, m.i.data(), split), beard = area(m, m.i.data() + split, m.i.size() - split);
    for (int k = 0; k < 3; ++k) {
        const uint32_t* i = L.indices.data() + L.first[k]; const double part = area(all, i, L.before[k]), chin = area(all, i + L.before[k], L.count[k] - L.before[k]);
        CHECK(L.before[k] == split >> (k + 1)); CHECK(std::abs(part / whole - 1.0) < 0.05); CHECK(std::abs(chin / beard - 1.0) < 0.05); CHECK(L.error[k] > 0.001f); CHECK(L.error[k] < 0.02f);
        int quarter[4] = { 0, 0, 0, 0 };      // (evenly round the head)
        for (uint32_t t = 0; t < L.before[k]; ++t) { const glm::vec3 p = all.v[i[t]].position; CHECK(p.x < 0.2f); ++quarter[(p.x > 0.0f ? 1 : 0) + (p.z > 0.0f ? 2 : 0)]; }
        for (int q : quarter) CHECK(std::abs(float(q) / float(L.before[k]) - 0.25f) < 0.05f);
    }
}

// What the cast's own files come to: a table (not a check; run by name).
TEST_CASE("skin lod: a head keeps its skin, however many hairs its brows have", "[skinlod]") {
    // (2027-01-02: a coarse head of 1800 triangles has 250 loose hairs in its brows; it was thinned as a haircut is, and its skin - one card - was left out, or 1.4 times as large)
    const auto skin_kept = [](const M& m, int kind) {
        const skinlod::Lods L = skinlod::build(m.v.data(), m.v.size(), m.i.data(), m.i.size(), m.i.size());
        M all = m; for (size_t i = 0; i < L.copy_of.size(); ++i) { Vertex v = m.v[L.copy_of[i]]; v.position = L.copy_at[i]; all.v.push_back(v); }
        const auto skin = [&](const uint32_t* idx, size_t n) {
            std::vector<uint32_t> s;
            for (size_t k = 0; k + 2 < n; k += 3) if (int(all.v[idx[k]].uv.x / 4.0f) == kind) s.insert(s.end(), idx + k, idx + k + 3);
            return area(all, s.data(), s.size());
        };
        const double whole = skin(m.i.data(), m.i.size());
        for (int k = 0; k < L.levels; ++k) { const double r = skin(L.indices.data() + L.first[k], L.count[k]) / whole; CHECK(r > 0.85); CHECK(r < 1.15); }
        return L.levels;
    };
    M m = tube(16, 24); const int kind = int(m.v[0].uv.x / 4.0f);
    for (Vertex& v : m.v) v.uv.x = 4.0f * float(kind) + 0.5f;
    for (int c = 0; c < 400; ++c) {
        const uint32_t b = uint32_t(m.v.size()); const glm::vec3 p(0.01f * float(c % 20), 2.0f + 0.01f * float(c / 20), 0.3f);
        for (const glm::vec3& q : { p, p + glm::vec3(0.002f, 0, 0), p + glm::vec3(0, 0.008f, 0), p + glm::vec3(0.002f, 0.008f, 0) }) m.v.push_back({ q, { 0, 0, 1 }, { 4.0f * 21.0f + 0.5f, 0.5f } });
        for (uint32_t k : { b, b + 1, b + 2, b + 2, b + 1, b + 3 }) m.i.push_back(k);
    }
    skin_kept(m, kind);
    int heads = 0;
    if (std::filesystem::exists("assets/people_mh")) for (const auto& e : std::filesystem::directory_iterator("assets/people_mh")) {
        const std::string name = e.path().stem().string();
        if (e.path().extension() != ".qchar" || name.find("_head_lod1") == name.npos) continue;
        std::ifstream f(e.path(), std::ios::binary);
        const std::vector<uint8_t> raw((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
        if (raw.size() < 16 || std::memcmp(raw.data(), "QCH1", 4) != 0) continue;
        uint32_t h[4]; std::memcpy(h, raw.data(), 16);
        startup::SkinData d; if (!d.decode(raw, 0.904f, h[2], h[3])) continue;
        INFO(name);
        M r; r.v = d.rest; r.i = d.indices;
        CHECK(skin_kept(r, 16) >= 1); ++heads;
    }
    INFO(heads);
}

TEST_CASE("skin lod: the cast", "[.skinlodcast]") {
    // every file of the cast (VIBE_TEST_LODS=<part of a name>): each level's triangles, its error and how much of the surface of each kind (head skin, hair, eyes ..) is left
    const char* want = std::getenv("VIBE_TEST_LODS");
    for (const auto& e : std::filesystem::directory_iterator("assets/people_mh")) {
        const std::string name = e.path().stem().string();
        if (e.path().extension() != ".qchar" || (want && name.find(want) == name.npos)) continue;
        std::ifstream f(e.path(), std::ios::binary);
        const std::vector<uint8_t> raw((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
        uint32_t h[4]; std::memcpy(h, raw.data(), 16);
        startup::SkinData d; REQUIRE(d.decode(raw, 0.904f, h[2], h[3]));
        const skinlod::Lods L = skinlod::build(d.rest.data(), d.rest.size(), d.indices.data(), d.indices.size(), d.indices.size());
        const auto at = [&](uint32_t i) { return i < d.rest.size() ? d.rest[i].position : L.copy_at[i - d.rest.size()]; };
        const auto kinds = [&](const uint32_t* idx, size_t n) {
            std::map<int, double> a;
            for (size_t t = 0; t + 2 < n; t += 3) {
                const uint32_t v = idx[t] < d.rest.size() ? idx[t] : L.copy_of[idx[t] - d.rest.size()];
                a[int(d.rest[v].uv.x / 4.0f)] += 0.5 * double(glm::length(glm::cross(at(idx[t + 1]) - at(idx[t]), at(idx[t + 2]) - at(idx[t]))));
            }
            return a;
        };
        const auto whole = kinds(d.indices.data(), d.indices.size());
        std::printf("%-34s %6u tris |", name.c_str(), h[3] / 3);
        for (int k = 0; k < L.levels; ++k) {
            std::printf(" %u %.1fmm", L.count[k] / 3, double(L.error[k]) * 1000.0);
            for (const auto& [kind, a] : kinds(L.indices.data() + L.first[k], L.count[k])) if (const double r = a / std::max(whole.at(kind), 1e-9); r < 0.85 || r > 1.2) std::printf(" [%d: %.2f]", kind, r);
            std::printf(";");
        }
        std::printf("\n");
    }
}
