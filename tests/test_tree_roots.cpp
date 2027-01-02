// Tree roots (engine/tree_roots.h): the same seed grows the same roots, every root ends below the
// ground - also once veg.vert has laid it on a slope - and the mesh's untraced part is what it says.
#include "engine/eztree.h"
#include "engine/tree_roots.h"
#include "engine/veg_root_lod.h"
#include "engine/veg_lod.h"

#include <catch2/catch_test_macros.hpp>

#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <vector>

using namespace vibe;

namespace {
// A tree as world_props_meshes.inl grows it: kind 1 oak, 2 birch, 3 spruce, 4 pine.
EzTreeOptions tree(int kind, uint32_t seed, float age, float amount) {
    EzTreeOptions o;
    o.seed = seed;
    o.evergreen = kind >= 3;
    o.habit.kind = kind;
    o.habit.age = age;
    o.leaf_kind = kind == 3 ? 1.0f : kind == 4 ? 3.0f : kind == 2 ? 2.0f : 0.0f;
    o.leaf_size = 0.6f;
    o.leaf_count = kind >= 3 ? 3 : 6;
    o.roots = amount;
    return o;
}
float height_of(int kind) { return kind == 2 ? 14.0f : kind >= 3 ? 22.0f : 16.0f; }

// The skeleton of a tree's roots, as eztree.cpp asks for it (trunk rings from its own mesh are
// not reachable here: a straight trunk of the same radius stands in).
roots::System skeleton(int kind, uint32_t seed, float age, float amount, float R0, roots::Params* out = nullptr) {
    roots::Params p;
    p.seed = seed; p.kind = kind; p.age = age; p.amount = amount; p.trunk_segs = 16;
    for (int i = 0; i < 4; ++i) p.trunk.push_back({ glm::vec3(0.0f, 1.2f * float(i), 0.0f), glm::quat(1, 0, 0, 0), R0 * (1.0f - 0.05f * float(i)) });
    if (out) *out = p;
    return roots::grow(p);
}

bool same_mesh(const game::LevelMesh& a, const game::LevelMesh& b) {
    if (a.verts.size() != b.verts.size() || a.idx != b.idx || a.rt_index_start != b.rt_index_start) return false;
    return std::memcmp(a.verts.data(), b.verts.data(), a.verts.size() * sizeof(game::LevelVertex)) == 0;
}
}  // namespace

TEST_CASE("roots: the same seed grows the same roots, another seed others", "[roots]") {
    for (int kind = 1; kind <= 4; ++kind) {
        const EzTreeOptions o = tree(kind, 1234u + uint32_t(kind), 0.6f, 1.0f);
        for (float detail : { 1.0f, 0.5f, 0.09f }) {
            game::LevelMesh a, b;
            build_ez_tree(a, o, detail, height_of(kind));
            build_ez_tree(b, o, detail, height_of(kind));
            CHECK(same_mesh(a, b));
        }
        const roots::System s1 = skeleton(kind, 77u, 0.5f, 1.0f, 0.35f), s2 = skeleton(kind, 77u, 0.5f, 1.0f, 0.35f);
        const roots::System s3 = skeleton(kind, 78u, 0.5f, 1.0f, 0.35f);
        REQUIRE(s1.roots.size() == s2.roots.size());
        for (size_t i = 0; i < s1.roots.size(); ++i) {
            REQUIRE(s1.roots[i].pts.size() == s2.roots[i].pts.size());
            CHECK(std::memcmp(s1.roots[i].pts.data(), s2.roots[i].pts.data(), s1.roots[i].pts.size() * sizeof(roots::RootSample)) == 0);
        }
        bool differs = s1.roots.size() != s3.roots.size();
        for (size_t i = 0; !differs && i < s1.roots.size(); ++i) differs = s1.roots[i].pts.back().c != s3.roots[i].pts.back().c;
        CHECK(differs);
    }
}

TEST_CASE("forest root bucket keeps every full crown triangle and uses only medium roots", "[roots][veglod]") {
    CHECK(veglod::root_bucket(0, 50, 10, 1, 640, 1) == 0);
    CHECK(veglod::root_bucket(0, 51, 10, 1, 640, 1) == 1);
    CHECK(veglod::root_bucket(0, 51, 10, 2, 640, 1) == 0);
    CHECK(veglod::root_bucket(2, 150, 10, 1, 640, 1) == 2);
    for (int kind = 1; kind <= 4; ++kind) {
        const auto o = tree(kind, 581u, 0.6f, 1.0f);
        game::LevelMesh full, medium;
        build_ez_tree(full, o, 1.f, height_of(kind));
        build_ez_tree(medium, o, 0.5f, height_of(kind));
        const auto n = uint32_t(full.verts.size());
        const auto mixed = veglod::medium_roots(full.idx, medium.idx, n, medium.rt_index_start,
            [&](uint32_t i) { return i < n ? full.verts.at(i).v : medium.verts.at(i-n).v; });
        REQUIRE(mixed.indices.size() < full.idx.size());
        REQUIRE(mixed.rt_start == medium.rt_index_start);
        REQUIRE(mixed.card_start < mixed.indices.size());
        CHECK(std::equal(mixed.indices.begin() + mixed.card_start, mixed.indices.end(),
                         full.idx.begin() + full.card_index_start, full.idx.end()));
        std::vector<uint32_t> expected;
        for (auto i : medium.idx) if (roots::is_root(medium.verts[i].v)) expected.push_back(i+n);
        for (auto i : full.idx) if (!roots::is_root(full.verts[i].v)) expected.push_back(i);
        CHECK(mixed.indices == expected);
    }
}

TEST_CASE("a far tree's foot is as fine as its nearest distance can show, and nothing else of it changes", "[roots][veglod]") {
    struct V { glm::vec3 position, normal; glm::vec2 uv; };
    struct R { uint32_t first_vertex, vertex_count, first_index, index_count, card_start, rt_start; };
    struct D { uint32_t indexCount; };
    // (the coarser a bucket, the further off it is first seen: the more the foot may move)
    float last = 0.0f;
    for (int b = 0; b < veglod::kDrawBuckets; ++b) {
        const float e = veglod::foot_error(b, 12.0f, 50000.0f, 0.15f);
        CHECK(e > last);
        last = e;
    }
    CHECK(last < 0.10f);
    for (int kind = 1; kind <= 4; ++kind) {
        CAPTURE(kind);
        auto o = tree(kind, 581u, 0.6f, 1.0f);
        o.forest_lod = true;
        game::LevelMesh m;
        build_ez_tree(m, o, 0.09f, height_of(kind));
        std::vector<V> v;
        for (const auto& q : m.verts) v.push_back({ q.p, q.n, { q.u, q.v } });
        std::vector<uint32_t> idx(7, 9999u);                       // (the list lies somewhere in the bank, others round it)
        idx.insert(idx.end(), m.idx.begin(), m.idx.end());
        idx.insert(idx.end(), 5, 8888u);
        R r{ 0, uint32_t(v.size()), 7, uint32_t(m.idx.size()), std::min(m.card_index_start, uint32_t(m.idx.size())), m.rt_index_start };
        D d{ r.index_count };
        auto split = [&](const std::vector<uint32_t>& l, size_t from, size_t n, std::vector<uint32_t>& foot, std::vector<uint32_t>& rest) {
            for (size_t t = from; t < from + n; t += 3) { auto& to = roots::is_root(v[l[t]].uv.y) ? foot : rest; to.insert(to.end(), l.begin() + long(t), l.begin() + long(t) + 3); }
        };
        std::vector<uint32_t> foot0, rest0, foot1, rest1;
        split(idx, r.first_index, r.index_count, foot0, rest0);
        const R was = r;
        CHECK(veglod::far_foot<V>(v, idx, r, d, 0.0f) == 0);       // no room to move: nothing happens
        const uint32_t gone = veglod::far_foot<V>(v, idx, r, d, 0.05f);
        REQUIRE(gone * 3 == was.index_count - r.index_count);
        CHECK(d.indexCount == r.index_count);
        CHECK(was.card_start - r.card_start == gone * 3);
        split(idx, r.first_index, r.index_count, foot1, rest1);
        CHECK(rest1 == rest0);                                      // trunk, limbs and leaves as they were, in their order
        CHECK(foot1.size() * 5 < foot0.size() * 3);
        CHECK(foot1.size() >= 36);                                  // (the flare stands)
        CHECK(idx[6] == 9999u);
        CHECK(idx[7 + was.index_count] == 8888u);
        R last_r{ 0, was.vertex_count, 0, was.index_count, was.card_start, was.rt_start };
        D last_d{ was.index_count };
        std::vector<uint32_t> last_idx = m.idx, foot2, rest2;
        CHECK(veglod::far_foot<V>(v, last_idx, last_r, last_d, 0.05f, true) * 3 == foot0.size());      // the last list: no roots, the rest whole
        split(last_idx, 0, last_r.index_count, foot2, rest2);
        CHECK(foot2.empty());
        CHECK(rest2 == rest0);
        // The foot is as high and as wide as it was, to the width of that error.
        auto box = [&](const std::vector<uint32_t>& l) { glm::vec3 a(1e9f), b(-1e9f); for (auto i : l) { a = glm::min(a, v[i].position); b = glm::max(b, v[i].position); } return std::pair(a, b); };
        CHECK(box(foot1).second.y > box(foot0).second.y - 0.06f);
    }
}

TEST_CASE("broken forest trees keep roots and shortened bare limbs in every mesh", "[forest][roots]") {
    for (int kind : {1,3}) {
        auto o = tree(kind, 581u, .88f, 1.f);
        o.habit.bare = 1.f;
        o.forest_lod = true;
        const float h = height_of(kind);
        game::LevelMesh bare;
        build_ez_tree(bare, o, 1.f, h);
        o.habit.broken = true;
        for (float detail : kVegDetail) {
            CAPTURE(kind, detail);
            game::LevelMesh mesh;
            build_ez_tree(mesh, o, detail, h);
            REQUIRE(!mesh.idx.empty());
            REQUIRE(mesh.idx.size() < bare.idx.size());
            REQUIRE(*std::max_element(mesh.idx.begin(),mesh.idx.end()) < mesh.verts.size());
            float top = 0.f;
            bool roots_present = false;
            for (const auto& v : mesh.verts) {
                REQUIRE(std::isfinite(glm::length(v.p)));
                REQUIRE((v.v == 8.f || roots::is_root(v.v)));
                roots_present |= roots::is_root(v.v);
                top = std::max(top, v.p.y);
            }
            REQUIRE(roots_present);
            REQUIRE(top > .3f*h);
            REQUIRE(top < .95f*h);
        }
    }
}

TEST_CASE("conifers keep supporting wood behind the outer sprays at every mesh level", "[roots][veglod]") {
    for (int kind : {3,4}) for (float detail : kVegDetail) {
        CAPTURE(kind, detail);
        auto o = tree(kind, 581u, 0.6f, 0.0f);
        o.forest_lod = true;
        game::LevelMesh mesh;
        build_ez_tree(mesh, o, detail, height_of(kind));
        float wood = 0.f, sprays = 0.f;
        for (const auto& v : mesh.verts) {
            if (v.v == 8.f) wood = std::max(wood, glm::length(glm::vec2(v.p.x, v.p.z)));
            if (v.v >= 9.f) sprays = std::max(sprays, glm::length(glm::vec2(v.p.x-v.n.x, v.p.z-v.n.z)));
        }
        REQUIRE(sprays > 0.5f);
        CHECK(wood + 0.15f >= sprays);
    }
}

TEST_CASE("forest LOD keeps near meshes and leaf attachments while reducing distant wood", "[roots][veglod]") {
    for (int kind = 0; kind <= 4; ++kind) {
        auto original = kind == 0 ? ez_preset_bush() : tree(kind, 581u, 0.6f, 1.0f);
        auto outdoor = original;
        outdoor.forest_lod = true;
        const float h = kind == 0 ? 2.0f : height_of(kind);
        for (float detail : kVegDetail) {
            CAPTURE(kind, detail);
            game::LevelMesh a, b;
            build_ez_tree(a, original, detail, h);
            build_ez_tree(b, outdoor, detail, h);
            if (detail >= 0.5f) {
                CHECK(same_mesh(a, b));
                continue;
            }
            CHECK(b.idx.size() <= a.idx.size());
            if (detail == 0.09f) CHECK(b.idx.size() < a.idx.size());
            REQUIRE(b.rt_index_start <= b.card_index_start);
            REQUIRE(b.card_index_start <= b.idx.size());
            REQUIRE(a.idx.size() - a.card_index_start == b.idx.size() - b.card_index_start);
            for (auto index : b.idx) REQUIRE(index < b.verts.size());
            for (size_t j = 0; j < b.idx.size() - b.card_index_start; ++j) {
                const auto& av = a.verts[a.idx[a.card_index_start + j]];
                const auto& bv = b.verts[b.idx[b.card_index_start + j]];
                REQUIRE(std::memcmp(&av, &bv, sizeof(av)) == 0);
            }
        }
    }
}

TEST_CASE("roots: they split, and every root ends below the ground, also on a slope", "[roots]") {
    int systems = 0;
    int long_roots = 0, wavy_roots = 0;      // (main roots over 1.5 m, and those that come out of the soil more than once)
    for (int kind = 0; kind <= 4; ++kind)
        for (uint32_t seed = 1; seed <= 12; ++seed)
            for (float age : { 0.1f, 0.5f, 0.95f })
                for (float R0 : { 0.06f, 0.25f, 0.6f }) {
                    const float amount = kind == 0 ? 0.15f : 0.3f + 0.1f * float(seed % 12);
                    const roots::System s = skeleton(kind, seed * 7919u, age, amount, R0);
                    ++systems;
                    REQUIRE(s.roots.size() >= 3);
                    int main_n = 0, sides = 0;
                    for (const auto& r : s.roots) (r.level == 0 ? main_n : sides)++;
                    CHECK(main_n >= 3);
                    if (kind != 0 && amount >= 0.8f && R0 >= 0.25f) CHECK(sides >= 1);
                    for (const auto& r : s.roots) {
                        REQUIRE(r.pts.size() >= 2);
                        if (r.level == 0) {
                            // a buttress's underside is sunk in the soil (no hollow under it) ...
                            for (const auto& q : r.pts)
                                if (glm::length(glm::vec2(q.c.x, q.c.z)) < s.R0 + 0.5f * r.lam) CHECK(q.c.y - q.ry < -0.03f);
                            // ... and a long root comes out of the soil and goes back in more than once
                            if (r.pts.back().s > 1.5f) {
                                int surfacings = 0; bool up = false;
                                for (const auto& q : r.pts) {
                                    const bool now = q.c.y + q.ry > 0.02f && glm::length(glm::vec2(q.c.x, q.c.z)) > s.R0 + 1.5f * r.lam;
                                    if (now && !up) ++surfacings;
                                    up = now;
                                }
                                ++long_roots; if (surfacings >= 2) ++wavy_roots;
                            }
                        }
                        // the tip: its top well under flat ground
                        const auto& tip = r.pts.back();
                        CHECK(tip.c.y + tip.ry < -0.15f);
                        // its last sixth all under the ground; nowhere a root floats (its underside at most
                        // a hand over the ground where it arches)
                        for (const auto& q : r.pts) {
                            if (q.s > 0.85f * r.pts.back().s) CHECK(q.c.y + q.ry < 0.02f);
                            CHECK(q.c.y - q.ry < -0.05f);      // (round 4: the underside always in the soil - no hollow under a crest)
                        }
                        // nowhere in the air on a slope either, once veg.vert has laid it there (outside the trunk)
                        for (float g : { 0.3f, 0.8f })
                            for (int dir = 0; dir < 4; ++dir) {
                                const glm::vec2 gd(std::cos(1.5708f * float(dir)), std::sin(1.5708f * float(dir)));
                                for (const auto& q : r.pts) {
                                    const float dh = glm::length(glm::vec2(q.c.x, q.c.z));
                                    if (dh < s.R0) continue;
                                    const float gr = g * glm::dot(gd, glm::vec2(q.c.x, q.c.z));
                                    const float y = q.c.y - q.ry + roots::ground_offset(roots::ground_weight(dh, s.R0), gr, 0.0f, 1.0f, 1.0f, q.c.y - q.ry);
                                    CHECK(y < gr + 0.25f);
                                }
                            }
                        // ... and laid on a slope by veg.vert's rule (tree_roots.h ground_offset): the tip stays
                        // under the slope, whichever way the root runs down or up it, exposed or not
                        for (float g : { 0.25f, 0.6f })
                            for (float exposure : { 0.0f, 1.0f })
                                for (int dir = 0; dir < 8; ++dir) {
                                    const float a = 0.785398f * float(dir);
                                    auto ground = [&](glm::vec3 p) { return g * (p.x * std::cos(a) + p.z * std::sin(a)); };
                                    const float w = roots::ground_weight(glm::length(glm::vec2(tip.c.x, tip.c.z)), s.R0);
                                    const float y = tip.c.y + tip.ry + roots::ground_offset(w, ground(tip.c), 0.0f, exposure, 1.0f, tip.c.y + tip.ry);
                                    CHECK(y < ground(tip.c) + 0.02f);
                                }
                    }
                    CHECK(s.flare_h > 0.0f);
                }
    CHECK(systems == 5 * 12 * 3 * 3);
    CHECK(wavy_roots >= long_roots * 3 / 5);      // (round 3: fewer, longer stretches at the surface)
    std::printf("[roots] %d of %d long main roots come out of the soil more than once\n", wavy_roots, long_roots);
}

TEST_CASE("roots: the mesh - weights, the untraced part, sizes", "[roots]") {
    for (int kind = 1; kind <= 4; ++kind) {
        const EzTreeOptions o = tree(kind, 4321u + uint32_t(kind) * 11u, 0.9f, 1.2f);
        size_t tris[4]{}, verts[4]{};
        double ms = 0.0;
        for (int l = 0; l < 4; ++l) {
            game::LevelMesh m, base;
            const auto t0 = std::chrono::steady_clock::now();
            build_ez_tree(m, o, kVegDetail[l], height_of(kind));
            ms += std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
            EzTreeOptions bare = o; bare.roots = 0.0f;
            build_ez_tree(base, bare, kVegDetail[l], height_of(kind));
            REQUIRE(m.rt_index_start <= m.card_index_start);
            REQUIRE(m.rt_index_start % 3 == 0);
            // every untraced triangle is a root's (its vertices carry a ground weight); root vertices are material 8
            for (uint32_t t = 0; t < m.rt_index_start; t += 3) {
                bool root = false;
                for (uint32_t k = 0; k < 3; ++k) { const float v = m.verts[m.idx[t + k]].v; CHECK(int(v + 0.5f) == 8); root = root || roots::is_root(v); }
                CHECK(root);
            }
            for (const auto& v : m.verts) {
                if (v.v > 8.0f && v.v < 8.5f) CHECK(int(v.v + 0.5f) == 8);
                if (roots::is_root(v.v)) { CHECK(v.p.y < 2.5f); CHECK(v.p.y > -1.6f); CHECK(glm::length(glm::vec2(v.p.x, v.p.z)) < 9.0f); }      // (nothing of the roots flies off)
                CHECK(std::isfinite(v.p.x)); CHECK(std::isfinite(v.n.y));
            }
            for (uint32_t i : m.idx) REQUIRE(i < m.verts.size());
            tris[l] = (m.card_index_start - (base.card_index_start)) / 3;
            verts[l] = m.verts.size() - base.verts.size();
            if (l > 0) CHECK(tris[l] <= tris[l - 1]);
        }
        CHECK(tris[0] > 2000);          // smooth close by ...
        CHECK(tris[0] < 22000);         // ... within a budget
        CHECK(tris[3] < 900);          // and little far away
        const size_t vsum = verts[0] + verts[1] + verts[2] + verts[3];
        std::printf("[roots] kind %d: root triangles by level %zu / %zu / %zu / %zu, %zu vertices in all four (%.0f KB at 32 B), "
                    "the whole tree's four levels built in %.1f ms\n",
                    kind, tris[0], tris[1], tris[2], tris[3], vsum, double(vsum) * 32.0 / 1024.0, ms);
    }
}

TEST_CASE("roots: the drawn ground's rise travels in the instance's spare slot", "[roots]") {
    for (float m : { -0.4f, -0.07f, 0.0f, 0.03f, 0.125f, 0.4f }) {
        const float w = roots::encode_lift(m);
        CHECK(w < -0.5f);                                              // (readers of the slot take <= 0 as "no squash")
        CHECK(std::abs(roots::decode_lift(w) - m) < 0.006f);
    }
    CHECK(roots::decode_lift(0.0f) == 0.0f);                          // (an instance without: nothing)
    CHECK(roots::decode_lift(1.3f) == 0.0f);                          // (a squashed rock: nothing)
    CHECK(roots::decode_lift(roots::encode_lift(2.0f)) <= 0.4f);
}

TEST_CASE("roots: a far root on steep ground goes down with the ground, and a wrong height moves it no further than kMaxDy", "[roots]") {
    // (2026-12-13 review: the shader alone clamped the ground's difference to 3 m; a 6 m root x a tree's scale 1.3 on a
    //  45 degree slope drops 7.8 m, so its far end hung up to 4.8 m in the air. The clamp is now kMaxDy in both.)
    CHECK(roots::kMaxDy >= 6.0f * 1.3f);                              // the longest root of the largest tree, 45 degrees
    CHECK(std::abs(roots::ground_offset(1.0f, -7.8f, 0.0f, 1.0f, 1.3f) + 7.8f) < 1e-4f);
    CHECK(roots::ground_offset(1.0f, -500.0f, 0.0f, 1.0f, 1.0f) == -roots::kMaxDy);
    CHECK(roots::ground_offset(1.0f, 500.0f, 0.0f, 1.0f, 1.0f) == roots::kMaxDy);
}

TEST_CASE("roots: nothing of the roots flies off, for any kind, age, amount and size", "[roots]") {
    int bad = 0;
    for (int kind = 1; kind <= 4; ++kind)
        for (uint32_t seed = 1; seed <= 6; ++seed)
            for (float age : { 0.05f, 0.4f, 0.9f })
                for (float amount : { 0.15f, 0.6f, 1.4f })
                    for (float H : { 4.0f, 12.0f, 28.0f }) {
                        const EzTreeOptions o = tree(kind, seed * 131u + uint32_t(kind), age, amount);
                        for (float detail : { 1.0f, 0.5f }) {
                            game::LevelMesh m;
                            build_ez_tree(m, o, detail, H);
                            for (const auto& v : m.verts)
                                if (roots::is_root(v.v) && (v.p.y > 2.5f || v.p.y < -1.6f || glm::length(glm::vec2(v.p.x, v.p.z)) > 9.0f || !std::isfinite(v.p.y))) {
                                    if (bad < 5) std::printf("[roots] stray vertex: kind %d seed %u age %.2f amount %.2f H %.0f detail %.1f at (%.2f, %.2f, %.2f)\n",
                                                             kind, seed, age, amount, H, detail, v.p.x, v.p.y, v.p.z);
                                    ++bad;
                                }
                        }
                    }
    CHECK(bad == 0);
}

// (2026-12-23, "the bottom part that goes in the ground is not always aligned with the tree trunk")
TEST_CASE("roots: on a slope the foot on the trunk's wall stays with the trunk, the roots go with the ground", "[roots]") {
    for (float rise : { -0.4f, 0.4f }) {
        CHECK(roots::ground_offset(0.0f, rise, 0.0f, 0.5f, 1.0f, 0.9f) == 0.0f);                 // the flare's top: where the trunk is
        CHECK(std::abs(roots::ground_offset(1.0f, rise, 0.0f, 1.0f, 1.0f, 0.1f) - rise) < 1e-5f);  // a root out there: the ground's
        CHECK(roots::ground_offset(0.0f, rise, 0.0f, 0.5f, 1.0f, 0.0f) < 0.0f);                  // the soil line: let into the slope, both sides
        float last = roots::ground_offset(0.0f, -0.4f, 0.0f, 0.5f, 1.0f, 0.0f);
        for (float y = 0.05f; y < 1.0f; y += 0.05f) { const float o = roots::ground_offset(0.0f, -0.4f, 0.0f, 0.5f, 1.0f, y); CHECK(o >= last); last = o; }
    }
}

TEST_CASE("roots: no buttress stands clear of the trunk", "[roots]") {
    // (2026-12-23: on old, thick trees the tops of the buttresses leaned out - an open, ragged collar round the trunk)
    for (int kind = 1; kind <= 4; ++kind)
        for (float R0 : { 0.25f, 0.5f, 0.8f })
            for (uint32_t seed = 1; seed <= 12; ++seed) {
                roots::Params p;
                const roots::System sys = skeleton(kind, seed * 97u, 1.0f, 1.4f, R0, &p);
                game::LevelMesh m;
                roots::emit(m, sys, p, 1.0f);
                float worst = 0.0f;
                for (const auto& v : m.verts) {
                    const float d = glm::length(glm::vec2(v.p.x, v.p.z));
                    if (d < 1.02f * R0) continue;
                    // the tallest any of its buttresses may be so far out
                    float top = 0.22f;
                    for (const auto& r : sys.roots)
                        if (r.level == 0) top = std::max(top, r.hs * std::exp(-(d - 0.45f * R0) / r.lam) + 0.22f);
                    worst = std::max(worst, v.p.y - 1.08f * top);
                }
                INFO("kind " << kind << " R0 " << R0 << " seed " << seed);
                CHECK(worst < 0.02f);
            }
}
