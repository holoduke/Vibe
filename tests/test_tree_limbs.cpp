// The limbs of the grown trees (engine/eztree.cpp "Habit growth"): close by they are round and run in bends, and every coarser mesh of
// a tree keeps each limb where it was. Tag [treelimbs].
#include "engine/eztree.h"
#include "engine/forest_bark.h"
#include "engine/world_props.h"

#include <catch2/catch_test_macros.hpp>
#include <glm/geometric.hpp>

#include <algorithm>
#include <vector>

using namespace vibe;

namespace {
struct Tube { std::vector<glm::vec3> line; uint32_t sides = 0; float radius = 0.0f, priority = 0.0f; };

// The bark tubes of a mesh, by the pattern their triangles are written in (forest_bark.h map_tubes reads the same).
std::vector<Tube> tubes(const game::LevelMesh& m) {
    std::vector<Tube> out;
    const size_t end = std::min<size_t>(m.card_index_start, m.idx.size());
    uint32_t last = ~0u;
    auto centre = [&](uint32_t first, uint32_t n) { glm::vec3 c(0.0f); for (uint32_t j = 0; j < n; ++j) c += m.verts[first + j].p; return c / float(n); };
    for (size_t t = m.rt_index_start; t + 5 < end;) {
        const uint32_t a = m.idx[t], n = m.idx[t + 1] - a;
        bool ok = n >= 3 && n <= 64 && size_t(a) + 2 * n <= m.verts.size() && t + 6 * n <= end;
        for (uint32_t j = 0; ok && j < n; ++j) ok = m.verts[a + j].v == 8.0f && m.verts[a + n + j].v == 8.0f && m.idx[t + 6 * j] == a + j && m.idx[t + 6 * j + 1] == a + n + j;
        if (!ok) { t += 3; continue; }
        if (last != a) {
            Tube u;
            u.sides = n; u.priority = std::floor(m.verts[a].u);
            u.line.push_back(centre(a, n));
            for (uint32_t j = 0; j < n; ++j) u.radius += glm::length(m.verts[a + j].p - u.line[0]) / float(n);
            out.push_back(u);
        }
        out.back().line.push_back(centre(a + n, n));
        last = a + n;
        t += 6 * n;
    }
    return out;
}
float arc(const Tube& t) { float s = 0.0f; for (size_t i = 0; i + 1 < t.line.size(); ++i) s += glm::distance(t.line[i], t.line[i + 1]); return s; }

EzTreeOptions grown(int kind, uint32_t seed) {
    EzTreeOptions o;
    o.seed = seed;
    o.evergreen = kind >= 3;
    o.habit.kind = kind; o.habit.age = 0.7f;
    o.leaf_count = 6; o.leaf_size = 0.7f; o.roots = 0.8f;
    o.forest_lod = true;
    return o;
}
}

TEST_CASE("the limbs of an oak and a pine run in bends and are round close by", "[treelimbs][forest]") {
    // How much longer a tree's limbs are than the straight line between their ends (the middle one).
    auto detour = [](const EzTreeOptions& o) {
        game::LevelMesh m;
        build_ez_tree(m, o, 1.0f, 18.0f);
        std::vector<float> d;
        for (const Tube& t : tubes(m)) if (t.radius > 0.03f && arc(t) > 2.0f) d.push_back(arc(t) / glm::distance(t.line.front(), t.line.back()) - 1.0f);
        std::sort(d.begin(), d.end());
        return d[d.size() / 2];
    };
    for (int kind : { 1, 4 })
        for (uint32_t seed : { 11u, 602u, 9173u }) {
            CAPTURE(kind, seed);
            EzTreeOptions o = grown(kind, seed);
            const float bent = detour(o);
            o.habit.crook = 0.0f;                               // (one sweep, as every limb was before 2026-12-31)
            const float sweep = detour(o);
            CAPTURE(bent, sweep);
            CHECK(bent > 0.007f);
            CHECK(bent > 1.4f * sweep);
            game::LevelMesh m;
            build_ez_tree(m, grown(kind, seed), 1.0f, 18.0f);
            std::vector<float> straight;
            for (const Tube& t : tubes(m)) {
                const float len = arc(t);
                if (t.radius > 0.07f) CHECK(t.sides >= 9);
                if (t.radius > 0.03f && len > 2.0f) straight.push_back(glm::distance(t.line.front(), t.line.back()) / len);
                // (no elbow so sharp that the bark folds over itself)
                for (size_t i = 1; i + 1 < t.line.size(); ++i) {
                    const glm::vec3 a = t.line[i] - t.line[i - 1], b = t.line[i + 1] - t.line[i];
                    if (glm::length(a) > 0.02f && glm::length(b) > 0.02f && t.radius > 0.03f) CHECK(glm::dot(glm::normalize(a), glm::normalize(b)) > 0.5f);
                }
            }
            REQUIRE(straight.size() > 5);
            CHECK(*std::min_element(straight.begin(), straight.end()) > 0.6f);      // (... and none runs in circles)
        }
}

TEST_CASE("a coarser mesh keeps every limb it draws where the closest one has it", "[treelimbs][forest]") {
    for (int kind : { 1, 2, 3, 4 }) {
        const EzTreeOptions o = grown(kind, 77u + uint32_t(kind));
        game::LevelMesh full;
        build_ez_tree(full, o, kVegDetail[0], 20.0f);
        const auto close = tubes(full);
        size_t before = full.idx.size();
        for (int l = 1; l < kVegLods; ++l) {
            CAPTURE(kind, l);
            game::LevelMesh m;
            build_ez_tree(m, o, kVegDetail[l], 20.0f);
            CHECK(m.idx.size() < before);
            before = m.idx.size();
            const auto far_off = tubes(m);
            REQUIRE(!far_off.empty());
            for (const Tube& t : far_off) {
                float best = 1e9f;
                for (const Tube& c : close) best = std::min(best, std::max(glm::distance(c.line.front(), t.line.front()), glm::distance(c.line.back(), t.line.back())));
                CHECK(best < 0.12f);
            }
        }
    }
}

TEST_CASE("a limb's foot lies on its parent's bark all round and takes over its normal", "[treelimbs][forest]") {
    for (int kind : { 1, 2, 4 }) for (uint32_t seed : { 11u, 602u, 9173u }) {
        CAPTURE(kind, seed);
        game::LevelMesh m;
        build_ez_tree(m, grown(kind, seed), 1.0f, 18.0f);
        // The rings of every tube, the trunk's first.
        struct Ring { uint32_t first, n; glm::vec3 c; float r; };
        std::vector<std::vector<Ring>> all;
        uint32_t last = ~0u;
        const size_t end = std::min<size_t>(m.card_index_start, m.idx.size());
        auto ring = [&](uint32_t a, uint32_t n) {
            Ring k{ a, n, glm::vec3(0.0f), 0.0f };
            for (uint32_t j = 0; j < n; ++j) k.c += m.verts[a + j].p / float(n);
            for (uint32_t j = 0; j < n; ++j) k.r += (m.verts[a + j].u - std::floor(m.verts[a + j].u)) / float(n);
            return k;
        };
        for (size_t t = m.rt_index_start; t + 5 < end;) {
            const uint32_t a = m.idx[t], n = m.idx[t + 1] - a;
            bool ok = n >= 3 && n <= 64 && size_t(a) + 2 * n <= m.verts.size() && t + 6 * n <= end;
            for (uint32_t j = 0; ok && j < n; ++j) ok = m.verts[a + j].v == 8.0f && m.verts[a + n + j].v == 8.0f && m.idx[t + 6 * j] == a + j && m.idx[t + 6 * j + 1] == a + n + j;
            if (!ok) { t += 3; continue; }
            if (last != a) all.push_back({ ring(a, n) });
            all.back().push_back(ring(a + n, n));
            last = a + n;
            t += 6 * n;
        }
        REQUIRE(all.size() > 5);
        const auto& trunk = all.front();
        int feet = 0;
        for (size_t i = 1; i < all.size(); ++i) {
            const auto& l = all[i];
            if (l.size() < 4 || l[0].n < 7) continue;
            // the trunk where the limb starts on its centre line
            size_t k = 0; float best = 1e9f, at = 0.0f;
            for (size_t j = 0; j + 1 < trunk.size(); ++j) {
                const glm::vec3 e = trunk[j + 1].c - trunk[j].c;
                const float t = glm::clamp(glm::dot(l[0].c - trunk[j].c, e) / glm::dot(e, e), 0.0f, 1.0f), d = glm::distance(l[0].c, trunk[j].c + e * t);
                if (d < best) { best = d; k = j; at = t; }
            }
            const float R = glm::mix(trunk[k].r, trunk[k + 1].r, at);
            if (best > 0.15f * R || l[0].r > 0.8f * R || l[0].c.y > 0.9f * trunk.back().c.y || l[0].c.y < 2.0f) continue;
            const glm::vec3 up = glm::normalize(trunk[k + 1].c - trunk[k].c), go = glm::normalize(l.back().c - l[0].c);
            if (std::abs(glm::dot(up, go)) > 0.85f || glm::distance(l.back().c, l[0].c) < 1.2f) continue;      // (nor the leaders it divides into: they start as the stem; nor the stubs of dead limbs)
            ++feet;
            for (uint32_t j = 0; j < l[1].n; ++j) {
                const auto& v = m.verts[l[1].first + j];
                const glm::vec3 o = v.p - l[0].c, out = o - up * glm::dot(o, up);
                CHECK(glm::length(out) < 1.06f * R);
                CHECK(glm::length(out) > 0.75f * R);
                CHECK(glm::dot(v.n, glm::normalize(out)) > 0.9f);
            }
            // ... and no ring of the foot folds back over the one before it
            for (size_t q = 1; q + 1 < std::min<size_t>(l.size(), 5); ++q)
                for (uint32_t j = 0; j < l[1].n; ++j)
                    CHECK(glm::dot(m.verts[l[q + 1].first + j].p - m.verts[l[q].first + j].p, glm::normalize(l[q + 1].c - l[0].c)) > -0.01f);
        }
        CHECK(feet >= 3);
    }
}

TEST_CASE("one bumps into the stem a tree has", "[treelimbs]") {
    CHECK(trunk_half(0.8f, 1.0f) > 0.7f);
    CHECK(trunk_half(0.12f, 1.0f) < 0.2f);
    CHECK(trunk_half(0.5f, 1.2f) < 0.5f * 1.2f);
    CHECK(trunk_half(0.0f, 1.0f) > 0.3f);
}
