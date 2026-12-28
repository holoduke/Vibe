// THE STONE CARPET (engine/stone_carpet.h, the C++ twin of shaders/stone_carpet.glsl and tuft_place.comp carpet_place):
// the same candidate always makes the same stone, the ground's material rule decides how many, hard ground and water
// carry none, the sizes follow the power law, and the meshes are closed stones of the right size.
#include "engine/stone_carpet.h"

#include <catch2/catch_test_macros.hpp>
#include <catch2/catch_approx.hpp>

using namespace vibe;
using namespace vibe::scarpet;

namespace {
// a slope of `deg` degrees: the normal's y
float ny_of(float deg) { return std::cos(deg * 3.14159265f / 180.0f); }
// The GPU uses the same fixed cell and rank for every band.
glm::vec2 candidate(int x, int z, uint32_t rank, uint32_t kind) {
    return kCell * glm::vec2(float(x) + hash01(x, z, 2u*rank, kind),
                             float(z) + hash01(x, z, 2u*rank+1u, kind));
}
// Sample 400 ranks in each of 80 world cells.
float kept_share(const Ground& g, uint32_t kind, float* mean_size = nullptr) {
    int n = 0, k = 0; double ss = 0.0;
    for (int cz = -4; cz < 4; ++cz)
        for (int cx = -5; cx < 5; ++cx)
            for (uint32_t i = 0; i < 400u; ++i) {
                const uint32_t c = i * kPerCell / 400u;
                const auto p = candidate(cx, cz, c, kind);
                const Stone s = decide(cx, cz, c, kind, p.x, p.y, g);
                ++n;
                if (s.there) { ++k; ss += s.size; }
            }
    if (mean_size) *mean_size = k ? float(ss / k) : 0.0f;
    return float(k) / float(n);
}
}  // namespace

TEST_CASE("stone carpet: the same candidate makes the same stone, every time", "[stone_carpet]") {
    Ground g; g.h = 40.0f; g.ny = ny_of(40.0f); g.wl = 20.9f;
    for (int cx = -3; cx <= 3; ++cx)
        for (uint32_t c = 0; c < 300u; ++c) {
            const auto p = candidate(cx, 2, c, 13u * 977u);
            REQUIRE(p.x >= float(cx) * kCell);
            REQUIRE(p.x <= float(cx + 1) * kCell);
            const Stone a = decide(cx, 2, c, 13u * 977u, p.x, p.y, g), b = decide(cx, 2, c, 13u * 977u, p.x, p.y, g);
            REQUIRE(a.there == b.there);
            REQUIRE(a.size == b.size);
            REQUIRE(a.shape == b.shape);
            REQUIRE(a.yaw == b.yaw);
            REQUIRE(a.bury == b.bury);
        }
}

TEST_CASE("stone carpet: sizes follow the power law between 2 and 30 cm", "[stone_carpet]") {
    REQUIRE(size_of(0.0f) == Catch::Approx(kSizeMin).margin(1e-5));
    REQUIRE(size_of(1.0f) == Catch::Approx(kSizeMax).margin(1e-4));
    int small = 0, big = 0;
    for (int i = 0; i < 10000; ++i) {
        const float s = size_of((float(i) + 0.5f) / 10000.0f);
        REQUIRE(s >= kSizeMin - 1e-5f);
        REQUIRE(s <= kSizeMax + 1e-4f);
        if (s < 0.05f) ++small;
        if (s > 0.20f) ++big;
    }
    // many pebbles, few big stones
    REQUIRE(small > 5000);
    REQUIRE(big > 100);
    REQUIRE(big < 600);
}

TEST_CASE("stone carpet: size bands cover each rank exactly once and keep it through a cell crossing", "[stone_carpet]") {
    const Schedule schedule;
    uint32_t first = 0, threads = 0;
    for (const Band& b : schedule.bands) {
        REQUIRE(b.start == threads);
        REQUIRE(b.first == first);
        REQUIRE(b.count > 0);
        REQUIRE(b.side % 2 == 1);
        // Immediately after the eye crosses a cell boundary, the closest
        // point in the discarded row must already be outside the fade.
        const float dropped = float(b.side / 2) * kCell;
        const float largest = rank_size(first, 0.0f);
        REQUIRE(dropped >= reach(largest));
        first += b.count;
        threads += b.side * b.side * b.count;
    }
    REQUIRE(first == kPerCell);
    REQUIRE(threads == schedule.threads);
    REQUIRE(threads < 2400000u);
    REQUIRE(reach(0.30f) > 125.0f);
    REQUIRE(reach(0.20f) > 80.0f);
    REQUIRE(reach(0.10f) > 25.0f);
    REQUIRE(reach(0.02f) < 5.0f);
    REQUIRE(reach(1.0f) == kBlockRange);
    float previous = kBlockMax + 0.0001f;
    for (uint32_t rank = 0; rank < kPerCell; ++rank) {
        const float size = ranked_size(-87, 72, rank, 13u * 977u);
        REQUIRE(size <= previous);
        previous = size;
    }
}

TEST_CASE("stone carpet: how many from the ground's material - none on flat turf, many on scree and rock", "[stone_carpet]") {
    Ground flat;  flat.h = 30.0f;  flat.ny = ny_of(4.0f);  flat.wl = 20.9f;
    Ground scree; scree.h = 30.0f; scree.ny = ny_of(44.0f); scree.wl = 20.9f;
    Ground rock;  rock.h = 30.0f;  rock.ny = ny_of(52.0f); rock.wl = 20.9f;
    Ground wall;  wall.h = 30.0f;  wall.ny = ny_of(75.0f); wall.wl = 20.9f;
    Ground high;  high.h = 95.0f;  high.ny = ny_of(4.0f);  high.wl = 20.9f;
    Ground sand;  sand.h = 92.0f;  sand.ny = ny_of(3.0f);  sand.wl = 20.9f; sand.sand = 1.0f;
    const uint32_t K = 13u * 977u;
    REQUIRE(kept_share(flat, K) == 0.0f);                 // a lowland meadow: none
    REQUIRE(kept_share(wall, K) == 0.0f);                 // a face too steep to hold loose stones
    const float s_rock = kept_share(rock, K), s_scree = kept_share(scree, K);
    REQUIRE(s_rock > 0.10f);
    REQUIRE(s_scree > 0.03f);                             // (scree lies in patches: a share of the slope)
    REQUIRE(kept_share(high, K) > 0.05f);                 // the stony high ground (the quarry's floor lies at 92 m)
    REQUIRE(kept_share(sand, K) > kept_share(high, K));   // the sandstone country more
    // the weight itself: 0..1 and growing with the slope up to the rock
    float prev = -1.0f;
    for (float deg = 0.0f; deg <= 50.0f; deg += 5.0f) {
        const float w = weight(0.5f, 0.5f, 30.0f, ny_of(deg), 20.9f, 0.0f) ;
        REQUIRE(w >= 0.0f);
        REQUIRE(w <= 1.0f);
        if (deg >= 40.0f) REQUIRE(w >= prev - 1e-6f);
        prev = w;
    }
}

TEST_CASE("stone carpet: no stones on roads, paving, buildings, nor in the water", "[stone_carpet]") {
    const uint32_t K = 13u * 977u;
    Ground road; road.h = 40.0f; road.ny = ny_of(45.0f); road.wl = 20.9f; road.hard = true;
    REQUIRE(kept_share(road, K) == 0.0f);
    Ground wet; wet.h = 21.0f; wet.ny = ny_of(45.0f); wet.wl = 20.9f;          // (10 cm over the water: still its edge)
    REQUIRE(kept_share(wet, K) == 0.0f);
    Ground under; under.h = 15.0f; under.ny = ny_of(45.0f); under.wl = 20.9f;
    REQUIRE(kept_share(under, K) == 0.0f);
}

TEST_CASE("stone carpet: the meshes are closed stones, 1 m across, four levels of one outline", "[stone_carpet]") {
    for (int k = 0; k < kShapes; ++k) {
        float hh0 = 0.0f; double vol0 = 0.0;
        for (int lv = 0; lv < 4; ++lv) {
            const StoneMesh M = make_stone(k, lv);
            const size_t tris = M.idx.size() / 3;
            REQUIRE(tris == size_t(lv == 0 ? 3072 : lv == 1 ? 768 : lv == 2 ? 192 : kDistantTriangles));
            if (lv == 3) {
                REQUIRE(M.p.size() == 11u);
                // Each directed edge has exactly one neighbour facing back.
                for (size_t t = 0; t < M.idx.size(); ++t) {
                    const uint32_t a = M.idx[t], b = M.idx[t / 3 * 3 + (t+1) % 3];
                    REQUIRE(a < M.p.size());
                    int pairs = 0;
                    for (size_t j = 0; j < M.idx.size(); ++j)
                        if (M.idx[j] == b && M.idx[j / 3 * 3 + (j+1) % 3] == a) ++pairs;
                    REQUIRE(pairs == 1);
                }
            }
            REQUIRE(M.p.size() == M.n.size());
            glm::vec3 lo(1e9f), hi(-1e9f);
            for (const glm::vec3& p : M.p) { lo = glm::min(lo, p); hi = glm::max(hi, p); }
            if (lv == 0) {
                REQUIRE(std::max(hi.x - lo.x, hi.z - lo.z) == Catch::Approx(1.0f).margin(1e-3));
                hh0 = M.half_h;
            }
            REQUIRE(M.half_h == Catch::Approx(hh0).margin(1e-5));        // (the shader sinks every level the same way)
            REQUIRE(M.half_h > 0.10f);
            REQUIRE(M.half_h < 0.45f);                                   // (field stones are flatter than they are wide)
            // closed and turned outward: the signed volume is positive and every normal points away from the middle
            double vol = 0.0;
            for (size_t t = 0; t < M.idx.size(); t += 3)
                vol += double(glm::dot(M.p[M.idx[t]], glm::cross(M.p[M.idx[t + 1]], M.p[M.idx[t + 2]]))) / 6.0;
            if (lv == 0) vol0 = vol;
            INFO("shape " << k << " level " << lv << ": " << vol << " of " << vol0);
            REQUIRE(vol0 > 0.03);
            REQUIRE(vol == Catch::Approx(vol0).epsilon(0.01));           // (no level shrinks or swells the stone: it would jump as it changes)
            for (const glm::vec3& p : M.p) REQUIRE(glm::length(p) < 0.80f);
            int out = 0;
            for (size_t i = 0; i < M.p.size(); ++i) out += glm::dot(M.n[i], M.p[i]) > 0.0f ? 1 : 0;
            REQUIRE(out > int(M.p.size() * 95 / 100));
        }
    }
}

// (2026-12-28: the shapes are measured from scans, a ray a point: one that missed would be a pit or a spike)
TEST_CASE("stone carpet: the scanned shapes have no pit and no spike", "[stone_carpet]") {
    for (int k = 0; k < scarpet::kShapes; ++k)
        for (int f = 0; f < 6; ++f)
            for (int j = 1; j < scarpet::kGrid; ++j)
                for (int i = 1; i < scarpet::kGrid; ++i) {
                    const auto r = [&](int jj, int ii) { return float(scarpet::kStoneRadius[k][(f * (scarpet::kGrid + 1) + jj) * (scarpet::kGrid + 1) + ii]); };
                    const float mean = 0.25f * (r(j - 1, i) + r(j + 1, i) + r(j, i - 1) + r(j, i + 1));
                    INFO("shape " << k << " face " << f << " point " << i << ", " << j);
                    CHECK(r(j, i) > 0.7f * mean); CHECK(r(j, i) < 1.6f * mean);
                }
}

TEST_CASE("stone carpet: the height under a stone is never over the drawn ground at a kink (round 2: floating pebbles)", "[stone_carpet]") {
    // a cut's or a fill's toe, a ditch, a terrace's foot: flat, then rising 1:1.5 from k (the samples are 1 m apart)
    for (int s = 0; s < 2; ++s)
        for (float k = -0.95f; k < 1.95f; k += 0.05f) {
            auto f = [&](float x) { const float v = std::max(0.0f, 1.5f * (x - k)); return s == 0 ? v : -v; };      // (s 1: a crest)
            for (float t = 0.0f; t <= 1.0f; t += 0.05f) {
                const float h = kink(f(-1.0f), f(0.0f), f(1.0f), f(2.0f), t);
                REQUIRE(h <= f(t) + 1e-4f);                         // never over it
                REQUIRE(h >= f(t) - 0.76f);                         // (a crest: at most the line between the samples' error)
                if (s == 0) REQUIRE(h == Catch::Approx(f(t)).margin(1e-4));      // a hollow's kink: exactly on it
            }
        }
    // smooth or plane ground: the line between the samples
    for (float t = 0.0f; t <= 1.0f; t += 0.1f) REQUIRE(kink(1.0f, 1.3f, 1.6f, 1.9f, t) == Catch::Approx(1.3f + 0.3f * t).margin(1e-5));
}

TEST_CASE("stone carpet: hard ground - a car park's slab, a road to its verge - takes no stone, nor its edge (round 3)", "[stone_carpet]") {
    const glm::vec4 pad(100.0f, 300.0f, 126.0f, 346.0f);              // (a car park's slab, as plant_gpu.cpp sends it: 30 cm more)
    REQUIRE(touches_rect(pad, 113.0f, 320.0f, 0.05f));               // on it
    REQUIRE(touches_rect(pad, 99.9f, 320.0f, 0.15f));                // a 30 cm stone beside it: its edge would come up through
    REQUIRE_FALSE(touches_rect(pad, 99.5f, 320.0f, 0.15f));          // clear of it
    // a road: the centre line, half width to the verge's edge
    REQUIRE(touches_road({ 0.0f, 0.0f }, { 50.0f, 0.0f }, 8.0f, 25.0f, 7.9f, 0.0f));
    REQUIRE(touches_road({ 0.0f, 0.0f }, { 50.0f, 0.0f }, 8.0f, 25.0f, 8.1f, 0.2f));
    REQUIRE_FALSE(touches_road({ 0.0f, 0.0f }, { 50.0f, 0.0f }, 8.0f, 25.0f, 8.5f, 0.2f));
    REQUIRE_FALSE(touches_road({ 0.0f, 0.0f }, { 50.0f, 0.0f }, 8.0f, 60.0f, 0.0f, 0.2f));      // (past the segment's end)
}

// (2026-12-23: the rich rocky ground of the volcano "in places away from it ... not everywhere": shaders/stony_land.glsl)
TEST_CASE("stone carpet: the rich rocky stretches are a sixth or so of the land, in large pieces, none at the castle or the sea", "[stones]") {
    int n = 0, full = 0, changes = 0, printed = 0;
    for (int j = -60; j < 60; ++j) {
        bool last = false;
        for (int i = -60; i < 60; ++i) {
            const float x = 40.0f * float(i) + 7.0f, z = 40.0f * float(j) - 1500.0f, s = scarpet::stony(x, z, 25.0f);      // (below where the mountains begin)
            REQUIRE((s >= 0.0f && s <= 1.0f));
            if (std::fmax(std::fabs(x), std::fabs(z)) < 900.0f) continue;
            ++n; const bool in = s > 0.5f;
            full += in; changes += in != last; last = in;
            if (s > 0.98f && printed < 60 && i % 4 == 0 && j % 4 == 0) { ++printed; std::printf("[stony] %.0f %.0f\n", double(x), double(z)); }
        }
    }
    std::printf("[stony] share %.3f, %d changes in %d samples\n", double(full) / n, changes, n);
    CHECK(double(full) / n > 0.08); CHECK(double(full) / n < 0.22);
    CHECK(changes < n / 10);
    CHECK(scarpet::stony(100.0f, -200.0f, 25.0f) == 0.0f);
    // (high up most of the land is stony, near the castle as well; not its yard)
    int high = 0, all = 0;
    for (int j = -40; j < 40; ++j) for (int i = -40; i < 40; ++i) {
        const float x = 40.0f * float(i) + 7.0f, z = 40.0f * float(j) - 5.0f;
        if (std::fmax(std::fabs(x), std::fabs(z)) < 270.0f) continue;
        ++all; high += scarpet::stony(x, z, 130.0f) > 0.4f;
    }
    CHECK(double(high) / all > 0.55);
    CHECK(scarpet::stony(60.0f, -50.0f, 130.0f) == 0.0f);
    for (int i = 0; i < 400; ++i) CHECK(scarpet::stony(37.0f * float(i) + 1000.0f, -2000.0f, 5.0f) == 0.0f);
}

// (2026-12-28, the owner: "Make sure indeed we have no popping in and smart lod levels". Where a stone changes level, how far the
//  outlines of the two lie apart, in pixels: the change has to be smaller than what the picture can show.)
TEST_CASE("stone carpet: a change of level moves the outline by less than a pixel", "[stone_carpet]") {
    const auto to_triangle = [](glm::vec3 p, glm::vec3 a, glm::vec3 b, glm::vec3 c) {
        const glm::vec3 n = glm::cross(b - a, c - a);
        const float A = glm::dot(n, n);
        const float u = glm::dot(glm::cross(c - b, p - b), n) / A, v = glm::dot(glm::cross(a - c, p - c), n) / A, w = 1.0f - u - v;
        if (u >= 0.0f && v >= 0.0f && w >= 0.0f) return std::abs(glm::dot(p - a, n)) / std::sqrt(A);
        const auto edge = [&](glm::vec3 e, glm::vec3 f) { const glm::vec3 d = f - e; return glm::length(p - e - d * glm::clamp(glm::dot(p - e, d) / glm::dot(d, d), 0.0f, 1.0f)); };
        return std::min({ edge(a, b), edge(b, c), edge(c, a) });
    };
    const float px[3] = { kLod0Px, kLod1Px, kLod2Px };
    for (int k = 0; k < kShapes; ++k)
        for (int lv = 0; lv < 3; ++lv) {
            const StoneMesh a = make_stone(k, lv), b = make_stone(k, lv + 1);
            std::vector<float> off;
            for (const glm::vec3& p : a.p) {
                float d = 1e9f;
                for (size_t t = 0; t < b.idx.size(); t += 3) d = std::min(d, to_triangle(p, b.p[b.idx[t]], b.p[b.idx[t + 1]], b.p[b.idx[t + 2]]));
                off.push_back(d * px[lv]);
            }
            std::sort(off.begin(), off.end());
            const float typical = off[off.size() / 2], most = off[off.size() * 95 / 100];
            INFO("shape " << k << ", level " << lv << " to " << lv + 1 << ": " << typical << " px, 95 % under " << most << " px, worst " << off.back());
            CHECK(typical < 0.35f);
            CHECK(most < 1.0f);
        }
}
