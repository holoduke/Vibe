// The rule for rocks that stand in groups (engine/rock_rule.h): few, apart, unlike, low, not tipped far.
#include <catch2/catch_test_macros.hpp>
#include <catch2/catch_approx.hpp>

#include "engine/rock_rule.h"
#include "engine/rock_lod.h"
#include "../shaders/part_coverage.glsl"
#include "../shaders/scan_cell.glsl"
#include "engine/slab_beds.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <vector>

TEST_CASE("a low roadside formation counts the slope toward burial without exposing its base", "[rock_rule]") {
    using rockrule::shelf_base;
    CHECK(shelf_base(9.3f, 10.f, 10.f, 2.f) == 9.3f);
    CHECK(shelf_base(7.5f, 9.5f, 10.f, 2.f) == 9.2f);
    CHECK(shelf_base(6.5f, 8.f, 10.f, 2.f) == 7.9f);
}

TEST_CASE("unwarped scan interiors cannot reach a seam even at maximum displacement", "[rock_rule]") {
    for (bool seams : {true,false}) {
        int direct=0;
        bool safe=true;
        for (int i=0;i<100;++i) for (int j=0;j<100;++j) {
            glm::vec2 p(-3.f+.01f*i, 7.f+.01f*j);
            if (vibe::rock_lod::scanNeedsWarp(p,seams)) continue;
            ++direct;
            for (float dx : {-.15f,.15f}) for (float dy : {-.15f,.15f}) {
                const auto f=p+glm::vec2(dx,dy)-glm::floor(p);
                const float edge=seams ? .09f : 0.f;
                if (f.x<edge || f.y<edge || f.x>=1.f-edge || f.y>=1.f-edge) safe=false;
            }
        }
        CHECK(safe);
        CHECK(direct>(seams ? 2500 : 4700));
    }
}

TEST_CASE("rock candidates retain trace margins and unfinished fades across large jumps", "[rock_rule]") {
    using namespace vibe::rock_lod;
    State rock;
    for (float range : {420.f, 900.f, 2800.f}) {
        for (float trace : {315.f, 1200.f}) {
            float edge = std::max(range, trace * trace_exit) + list_step;
            CHECK(needs_update(rock, edge*edge, range, trace));
            CHECK_FALSE(needs_update(rock, (edge+1.f)*(edge+1.f), range, trace));
        }
    }
    REQUIRE(rock.update(2, 0, 10, false));
    CHECK(needs_update(rock, 1.e10f, 900.f, 1200.f));
    REQUIRE(rock.update(-1, 1, 10, true));
    CHECK(needs_update(rock, 1.e10f, 900.f, 1200.f));
    REQUIRE(rock.update(-1, 11, 10, true));
    CHECK_FALSE(needs_update(rock, 1.e10f, 900.f, 1200.f));
}

TEST_CASE("screen size changes blend neighbouring rock meshes even across skipped levels", "[rock_rule]") {
    using namespace vibe::rock_lod;
    // The two identical errors cause one level to be skipped by the picker.
    const float error[]{.05f, .085f, .087f, .087f, .20f};
    const uint32_t count[]{6000, 3000, 1500, 750, 375};
    MeshThresholds mesh;
    mesh.prepare(12000, count, 5);
    auto blend = [&](float d, float pixels) {
        return mesh.blend(error, 5, 12000, 25.f, 1.f, d, pixels, 360.f, 1.f, 1.f);
    };
    float previous = -1.f;
    for (int step = 40; step <= 1200; ++step) {
        const float d = .25f * step;
        const MeshBlend b = blend(d, 1000.f);
        REQUIRE(b.fine >= -1);
        REQUIRE(b.coarse <= 4);
        REQUIRE(b.coarse == b.fine + (b.coarse_share > 0.f ? 1 : 0));
        const float level = float(b.fine) + b.coarse_share;
        REQUIRE(level >= previous);
        REQUIRE(level - previous < .12f);
        previous = level;
    }
    CHECK(previous == 4.f);
    const auto mid = blend(55.f, 1000.f);
    CHECK(mid.fine == -1);
    CHECK(mid.coarse == 0);
    CHECK(mid.coarse_share == blend(110.f, 2000.f).coarse_share);
    CHECK(blend(65.f, 1000.f).coarse_share == 0.f);
    for (int i = 0; i < 100; ++i) {
        const float noise = (i + .5f) * .01f;
        const bool fine = !part_coverage_drop(noise, mid.coarse_share, .3f, true);
        const bool coarse = !part_coverage_drop(noise, mid.coarse_share, .3f, false);
        REQUIRE(int(fine) + int(coarse) == int(noise < .7f));
    }
}

TEST_CASE("rock blend thresholds follow the shared mesh picker across budgets and zoom", "[rock_rule]") {
    using namespace vibe;
    const uint32_t count[]{8301, 4152, 2016, 960, 450, 180, 90, 42};
    rock_lod::MeshThresholds mesh;
    mesh.prepare(15000, count, 8);
    const float error[]{.005f, .012f, .024f, .03f, .07f, .12f, .16f, .23f};
    for (float scale : {.32f, .72f, 1.5f, 3.2f}) {
        float scaled[8];
        for (int k = 0; k < 8; ++k) scaled[k] = error[k] * scale;
        for (float px : {324.f, 1150.f})
            for (float tol : {.7f, 1.5f})
                for (float d = .51f; d < 600.f; d *= 1.06f) {
                    const auto b = mesh.blend(error, 8, 15000, 2.5f, scale, d, px, 360.f, tol, .85f);
                    // Reference the exact picker across the transition band.
                    const float start = std::max(.5f, d * .84f);
                    float reference = 0.f;
                    for (int i = 0; i < 128; ++i) {
                        const float t = (i + .5f) / 128.f;
                        const float at = start + (d - start) * t;
                        const int k = pick_mesh_lod(scaled, count, 8, 15000, 2.5f * scale, at, px, 360.f, tol, .85f);
                        reference += float(k) * (6.f * t * (1.f - t) / 128.f);
                    }
                    REQUIRE(std::abs(reference - (b.fine + b.coarse_share)) < .035f);
                }
    }
}

TEST_CASE("a rock's shadow grows in as one walks up to it", "[rock_rule]") {
    using namespace vibe::rock_lod;
    for (float r : { 0.12f, 0.3f, 0.6f, 0.9f, 1.5f, 3.0f })
        for (float least : { kTracedLook, 0.02f, 0.05f }) {
            const auto share = [&](float d) { return r / d > least || d < kTracedNear ? traced_share(r / d, d, least) : 0.0f; };
            float was = 0.0f, most = 0.0f;
            for (float d = 320.0f; d > 1.0f; d -= kTracedStep) {      // (the list is made again every kTracedStep metres)
                const float s = share(d);
                CHECK(s >= was - 1e-4f);
                most = std::max(most, s - was);
                was = s;
            }
            INFO("radius " << r << " m, least look " << least << ": the largest step " << most);
            CHECK(was == 1.0f);
            CHECK(most < 0.36f);
        }
    CHECK(traced_share(0.0182f, 200.0f, kTracedLook) == 1.0f);      // (whole where it used to come in)
}

TEST_CASE("streamed rock silhouettes arrive gradually before the cell boundary", "[rock_rule]") {
    using namespace vibe::rock_lod;
    // The projected radius and the physical distance each close the
    // silhouette before their own hard cut. A delayed cell fades in too.
    auto weight = [](float d, float r, float px, float ms) {
        return rock_coverage(d, r, outcrop_range, px, 1.5f, ms);
    };
    CHECK(weight(200.f, 2.f, 6.f, 1000.f) == 1.f);
    CHECK(weight(250.f, 2.f, 6.f, 1000.f) > .3f);
    CHECK(weight(250.f, .4f, 6.f, 1000.f) == 0.f);
    CHECK(weight(outcrop_range, 2.f, 6.f, 1000.f) == 0.f);
    CHECK(weight(110.f, 1.f, 1.5f, 1000.f) == 0.f);
    CHECK(weight(110.f, 1.f, 2.f, 1000.f) < 1.f);
    CHECK(weight(110.f, 1.f, 2.f, 1000.f) > 0.f);
    CHECK(weight(110.f, 1.f, 6.f, 0.f) == 0.f);
    CHECK(weight(110.f, 1.f, 6.f, 230.f) == .5f);
    CHECK(weight(10.f, 1.f, 6.f, 0.f) == 1.f);
    CHECK(rock_prefetch > 100.f * .46f);
    for (float r : {.25f, .7f, 1.4f, 2.4f}) {
        float prior = 1.f;
        for (int d=1; d<=360; ++d) {
            float cover = weight(float(d),r,500.f*r/d,1000.f);
            REQUIRE(cover <= prior);
            REQUIRE(prior - cover < .065f);
            prior = cover;
        }
        CHECK(prior == 0.f);
    }
}

TEST_CASE("rock levels hold their silhouette across both sides of each threshold", "[rock_rule]") {
    using vibe::rock_lod::select;
    CHECK(vibe::rock_lod::wall_reach(36.f) > vibe::rock_lod::wall_reach(9.f));
    CHECK(vibe::rock_lod::wall_reach(100.f) <= .46f);
    CHECK_FALSE(vibe::rock_lod::adds_face(0, 0));
    CHECK_FALSE(vibe::rock_lod::adds_face(2, 15));
    CHECK(vibe::rock_lod::adds_face(5, 15));
    CHECK(vibe::rock_lod::adds_face(1, 1));
    CHECK(select(-1, 900.f, 1.f, 900.f) == -1);
    CHECK(select(2, 930.f, 1.f, 900.f) == 2);
    CHECK(select(2, 980.f, 1.f, 900.f) == -1);
    CHECK(select(0, 60.f, 1.f, 900.f) == 0);
    CHECK(select(1, 60.f, 1.f, 900.f) == 1);
    CHECK(select(1, 54.f, 1.f, 900.f) == 0);
    CHECK(select(2, 185.f, 1.f, 900.f) == 2);
    CHECK(select(1, 185.f, 1.f, 900.f) == 1);
    CHECK(select(1, 200.f, 1.f, 900.f) == 2);
    CHECK(select(2, 54.f, .35f, 900.f) == 1);
    CHECK(select(1, 18.f, .35f, 900.f) == 0);
}

TEST_CASE("cliff silhouettes arrive inside their stream radius and keep detail when zoomed", "[rock_rule]") {
    using namespace vibe::rock_lod;
    for (bool coast : {false,true}) {
        const float range = wall_range(26.f, coast);
        CHECK(range == (coast ? 1120.f : 820.f));
        CHECK(wall_range(7.f, coast) > (coast ? 615.f : 430.f));
        CHECK(wall_range(1.f, coast) < 150.f);
        CHECK(range + 100.f < wall_load(coast));
        CHECK(range * 1.08f + 100.f < wall_free(coast));
        CHECK(select(-1, range - 1.f, .4f, range) == 2);
        CHECK(select(2, range * 1.04f, .4f, range) == 2);
        CHECK(select(2, range * 1.09f, .4f, range) == -1);
        CHECK(wall_hide(range * .75f, range) == 0.f);
        CHECK(wall_hide(range, range) == 1.f);
        float previous = 0.f;
        for (int d = 0; d <= int(range); ++d) {
            const float hide = wall_hide(float(d), range);
            REQUIRE(hide >= previous);
            REQUIRE(hide - previous < .01f);
            previous = hide;
        }
    }
    const float normal = wall_detail(.35f, 16.f, 500.f);
    const float zoomed = wall_detail(.35f, 16.f, 1400.f);
    CHECK(select(-1, 100.f, normal, 820.f) == 2);
    CHECK(select(-1, 100.f, zoomed, 820.f) == 1);
    CHECK(wall_detail(.35f, 16.f, 10000.f) == .7f);
    CHECK(wall_detail(.35f, 16.f, 0.f) == .35f);
}

TEST_CASE("the distance fade clips both rock levels to one silhouette without gaps", "[rock_rule]") {
    using namespace vibe::rock_lod;
    for (int step = 0; step <= 16; ++step) {
        const float hide = float(step) / 16.f;
        for (int frame = 1; frame <= 12; ++frame) {
            const float blend = float(frame) / 13.f;
            int visible = 0;
            for (int pixel = 0; pixel < 256; ++pixel) {
                const float noise = float(pixel) / 256.f;
                const bool incoming = !part_coverage_drop(noise, blend, hide, false);
                const bool outgoing = !part_coverage_drop(noise, -blend, hide, false);
                REQUIRE(outgoing == !part_coverage_drop(noise, blend, hide, true));
                REQUIRE_FALSE((incoming && outgoing));
                REQUIRE((incoming || outgoing) == !part_coverage_drop(noise, 0.f, hide, false));
                visible += incoming + outgoing;
            }
            CHECK(visible == 256 - step * 16);
        }
    }
}

TEST_CASE("a rock can borrow a resident level and finish a fade before reversing", "[rock_rule]") {
    using namespace vibe::rock_lod;
    struct Level { bool made = false; };
    std::array<Level, 3> levels{};
    levels[2].made = true;
    State s;
    CHECK(s.update(resident(levels, -1, 0), 30, 12, true));
    CHECK(s.level == 2);
    CHECK(s.previous == -1);
    CHECK(resident(levels, 2, 0) == 2);
    levels[0].made = true;
    CHECK_FALSE(s.update(0, 37, 12, true));
    CHECK(s.update(0, 42, 12, true));
    CHECK(s.level == 0);
    CHECK(s.previous == 2);
    CHECK_FALSE(s.update(2, 51, 12, true));
    CHECK(s.update(2, 54, 12, true));
    CHECK(s.previous == 0);
    CHECK(s.update(-1, 66, 12, true));
    CHECK(s.previous == 2);
    CHECK(s.update(-1, 78, 12, true));
    CHECK(s.previous == State::idle);
    CHECK(s.update(0, 79, 12, false));
    CHECK(s.previous == State::idle);
    levels[2].made = false;
    CHECK(resident(levels, -1, 2) == -1);
    CHECK(priority(35, 83, true) > priority(.4f, 31, true));
    CHECK(priority(10, 30, true) > priority(10, 30, false));
}

namespace {
// A cluster as world_props.cpp lays it out, with the numbers the old rule drew (u1..u3 in 0..1).
struct Member { float x, z, size, sink, squash; };
std::vector<Member> cluster(float x, float z, float size, int n, float seed) {
    std::vector<Member> out;
    for (int k = 0; k < n; ++k) {
        const float u1 = rockrule::hash(seed, float(k), 11.0f), u2 = rockrule::hash(seed, float(k), 12.0f), u3 = rockrule::hash(seed, float(k), 13.0f);
        const float ang = seed + float(k) * 2.4f + u1 * 0.6f;
        float d = k == 0 ? 0.0f : size * (0.6f + 0.6f * u2);
        float s = size * (k == 0 ? 1.0f : 0.45f + 0.45f * u3);
        const float px = x + std::cos(ang) * d, pz = z + std::sin(ang) * d;
        if (!rockrule::member_kept(k, rockrule::hash(px, pz, 3.0f))) continue;
        float sink_k = 1.0f;
        if (k > 0) {
            const float m = rockrule::member_size(rockrule::hash(px, pz, 4.0f));
            d = rockrule::member_apart(d);
            s *= m;
            sink_k = rockrule::member_sink_k(m);
        }
        const float qx = x + std::cos(ang) * d, qz = z + std::sin(ang) * d;
        out.push_back({ qx, qz, s, rockrule::sink_share(rockrule::hash(qx, qz, 1.0f), sink_k), rockrule::member_squash(rockrule::hash(px, pz, 5.0f)) });
    }
    return out;
}
}  // namespace

TEST_CASE("a cluster: the main rock and at most three others, each well away from it", "[rock_rule]") {
    int total = 0, clusters = 0;
    for (int c = 0; c < 400; ++c) {
        const float x = -800.0f + 37.3f * float(c), z = 600.0f - 51.7f * float(c);
        const float size = 2.5f + 4.5f * rockrule::hash(x, z, 20.0f);
        const int n = 3 + c % 4;                                    // (3 - 6 asked for, as the old rule did)
        const std::vector<Member> m = cluster(x, z, size, n, 0.37f * float(c));
        REQUIRE(!m.empty());
        REQUIRE(m.size() <= size_t(rockrule::kMaxMembers));
        REQUIRE(m[0].size == size);                                 // (the main rock is always there, at its size)
        for (size_t i = 1; i < m.size(); ++i) {
            const float d = std::hypot(m[i].x - m[0].x, m[i].z - m[0].z);
            REQUIRE(d >= rockrule::kMinApart * size - 1e-3f);       // (not within the main rock's own width)
            REQUIRE(m[i].size < 0.9f * size + 1e-4f);               // (none as large as the main rock)
        }
        total += int(m.size()); ++clusters;
    }
    // (on average well under the 4.5 the old rule stood)
    REQUIRE(float(total) / float(clusters) < 3.0f);
    REQUIRE(float(total) / float(clusters) > 1.5f);                 // (still a group, not lone rocks)
}

TEST_CASE("every rock of a group lies in the ground: 30 - 72 % of it, the small ones deepest", "[rock_rule]") {
    for (int i = 0; i <= 20; ++i) {
        const float h = float(i) / 20.0f;
        const float lone = rockrule::sink_share(h, 1.0f);
        REQUIRE(lone >= 0.30f - 1e-5f);
        REQUIRE(lone <= 0.62f + 1e-5f);
        // (a member of 42 % size lies deeper than a full one with the same number, and never wholly under)
        const float small = rockrule::sink_share(h, rockrule::member_sink_k(rockrule::member_size(0.0f)));
        REQUIRE(small >= lone);
        REQUIRE(small <= 0.72f + 1e-5f);
        REQUIRE(rockrule::member_squash(h) <= 0.92f + 1e-5f);       // (a member is never taller than it was)
    }
    REQUIRE(rockrule::member_sink_k(1.0f) == 1.0f);
}

TEST_CASE("no rock of a group is tipped past 26 degrees, whatever the region's dip", "[rock_rule]") {
    for (float dip = 0.0f; dip < 1.6f; dip += 0.05f)
        for (int i = 0; i <= 10; ++i) {
            const float h = float(i) / 10.0f;
            REQUIRE(rockrule::tilt(dip, h) <= rockrule::kMaxTilt + 1e-6f);
            REQUIRE(rockrule::tilt(dip, h) <= dip + 1e-6f);
            REQUIRE(rockrule::formation_tilt(dip, h) <= rockrule::kMaxTilt + 1e-6f);
            REQUIRE(rockrule::formation_tilt(dip, h) <= dip + 1e-6f);
        }
    // (two rocks of one cluster do not lean alike: the share of the dip is each rock's own)
    REQUIRE(std::abs(rockrule::tilt(0.4f, 0.1f) - rockrule::tilt(0.4f, 0.9f)) > 0.1f);
}

TEST_CASE("formations beside a road: more bare road between two than the formation is long", "[rock_rule]") {
    for (float w = 4.0f; w <= 40.0f; w += 3.0f)
        for (int i = 0; i <= 10; ++i) {
            const float u = float(i) / 10.0f;
            const float gap = rockrule::lane_gap(w, u);             // (from one's start to where the next may start)
            REQUIRE(gap - w >= 0.9f * w + 12.0f - 1e-3f);            // (the bare stretch after it)
            REQUIRE(gap > 0.85f * w + 14.0f);                       // (more than the old rule's largest)
        }
    REQUIRE(rockrule::lane_gap(10.0f, 1.0f) - rockrule::lane_gap(10.0f, 0.0f) > 20.0f);    // (and the gaps differ)
    // (a fifth to a third of its height in the ground: a 15 m buttress stands 10 - 12 m, not 15)
    REQUIRE(rockrule::lane_bury(15.0f, 0.0f) >= 3.0f - 1e-4f);
    REQUIRE(rockrule::lane_bury(15.0f, 1.0f) <= 5.0f);
    REQUIRE(rockrule::lane_size(1.0f) < 1.0f);
}

// A rock's WHOLE footprint is asked against what is kept clear (2026-12-10): the castle car park had a grassy boulder
// standing up through its asphalt - a cluster member / pavement whose centre lay outside the keep-out discs.
TEST_CASE("a rock whose footprint reaches into a kept-clear place is left out, not only one whose centre is in it", "[rock_rule]") {
    struct Disc { float x, y, z; };
    // the car park's discs as veg_zones.cpp lays them (7.5 m, a 6 x 6.5 m grid over the slab and 2 m round it)
    std::vector<Disc> discs;
    for (float z = 324.0f - 2.0f; z <= 346.0f + 2.1f; z += 6.5f)
        for (float x = 100.0f - 2.0f; x <= 126.0f + 2.1f; x += 6.0f) discs.push_back({ x, z, 7.5f });
    // a 6 m boulder centred 9 m north of the slab's edge: its centre is clear, its footprint is not
    const float s = 6.0f, x = 113.0f, z = 324.0f - 9.0f;
    REQUIRE_FALSE(rockrule::reaches_into(discs, x, z, 0.0f));
    REQUIRE(rockrule::reaches_into(discs, x, z, rockrule::footprint(false, s)));
    // a pavement reaches further than a boulder of the same scale
    REQUIRE(rockrule::footprint(true, s) > rockrule::footprint(false, s));
    // nothing in a kept-clear place's whole slab can take a rock of any size
    for (float px = 100.0f; px <= 126.0f; px += 0.5f)
        for (float pz = 324.0f; pz <= 346.0f; pz += 0.5f) REQUIRE(rockrule::reaches_into(discs, px, pz, rockrule::footprint(false, 0.9f)));
    // and far away nothing is refused
    REQUIRE_FALSE(rockrule::reaches_into(discs, 200.0f, 200.0f, rockrule::footprint(true, 8.0f)));
}

// The slab rock (2026-12-14, the owner: "the horizontal slabs of rock near river are too thin ... more as one piece"):
// thick beds fused into one body, no upper bed hanging past the one under it, the base under the origin.
TEST_CASE("a slab rock is a few thick beds fused into one piece", "[rock_rule]") {
    for (int pi = 0; pi < 40; ++pi) {
        const float seed = 3.7f + 6.1f * float(pi);
        const auto B = slabrock::beds(seed);
        REQUIRE(B.size() >= 2);
        REQUIRE(B.size() <= 3);
        REQUIRE(slabrock::kOrigin + B[0].yc - B[0].th < 0.0f);                         // (the base lies under the origin: sunk, no underside)
        for (size_t i = 0; i < B.size(); ++i) {
            const float thick = 2.0f * (B[i].th + 0.018f);
            REQUIRE(thick >= 0.34f);
            REQUIRE(thick / (2.0f * B[i].r) >= 0.16f);                                 // (not a plate: thickness to width)
            if (i == 0) continue;
            const float top_below = B[i - 1].yc + B[i - 1].th, bot = B[i].yc - B[i].th - 0.018f;
            REQUIRE(top_below - bot >= 0.3f * thick);                                  // (overlaps the bed under it: no gap, no seam)
            const float shift = glm::length(B[i].off - B[i - 1].off);
            float lo_min = 1e9f, up_max = 0.0f;
            for (int k = 0; k < 5; ++k) { lo_min = std::min(lo_min, B[i - 1].rad[k]); up_max = std::max(up_max, B[i].rad[k]); }
            REQUIRE(up_max + shift <= lo_min + 0.05f);                                 // (stays inside the bed under it: no overhanging lip)
        }
    }
    // a pavement's bed, laid in the world, is 0.35 - 1 m thick
    for (float u = 0.0f; u <= 1.0f; u += 0.1f) {
        const float s = slabrock::pavement_size(u), q = slabrock::pavement_squash(u);
        REQUIRE(s * q * 0.34f >= 0.35f - 1e-3f);
        REQUIRE(s * q * 0.46f <= 1.7f);
    }
}

// The worn kit's bank shelf (2026-12-14): never laid so small that its three slabs are thin plates.
TEST_CASE("a bank shelf is laid only where its slabs come out thick", "[rock_rule]") {
    REQUIRE_FALSE(slabrock::shelf_ok(0.5f));                                   // (a stream step's pile at half size: 0.27 m plates)
    REQUIRE(slabrock::shelf_ok(slabrock::shelf_min_scale()));
    REQUIRE(slabrock::kShelfSlab * slabrock::shelf_min_scale() >= 0.45f - 1e-4f);
    for (float sc = 0.45f; sc <= 0.75f; sc += 0.05f) REQUIRE(slabrock::shelf_ok(std::max(sc, slabrock::shelf_min_scale())));
}

TEST_CASE("rock rule: on a slope a boulder goes under the lowest ground beneath its rim", "[rock_rule]") {
    CHECK(rockrule::slope_sink(0.4f, 0.0f) == 0.4f);            // level ground: as it was
    CHECK(rockrule::slope_sink(0.4f, 0.7f) > 0.7f);             // the downhill rim in the ground
    CHECK(rockrule::slope_sink(0.4f, 3.0f) == 0.90f);           // a tenth of it still shows
    CHECK(rockrule::slope_sink(0.95f, 0.0f) == 0.95f);
}

TEST_CASE("rock rule: a round boulder lies in the ground up to its belly", "[rock_rule]") {
    struct P { float x, y, z; };
    const auto points = [](float squash, float lift) {
        std::vector<P> v;
        for (int i = 0; i <= 40; ++i) for (int j = 0; j < 48; ++j) {
            const float a = 3.14159265f * float(i) / 40.0f, b = 6.2831853f * float(j) / 48.0f;
            v.push_back({ std::sin(a) * std::cos(b), lift + squash * std::cos(a), std::sin(a) * std::sin(b) });
        }
        return v;
    };
    const auto of = [](const std::vector<P>& v) { return rockrule::belly(v.size(), [&](size_t i) { return v[i]; }); };
    // a ball round its origin comes out to nine tenths of its width 0.44 under its middle; the same shape higher or flatter, the same share
    const float ball = of(points(1.0f, 0.0f));
    CHECK(ball < -0.30f); CHECK(ball > -0.55f);
    CHECK(std::abs(of(points(1.0f, 3.0f)) - (ball + 3.0f)) < 1e-3f);
    CHECK(std::abs(of(points(0.5f, 0.0f)) - 0.5f * ball) < 1e-3f);
    // a block with upright sides has none: its belly is its bed
    std::vector<P> box;
    for (int k = 0; k <= 10; ++k) for (int i = -5; i <= 5; ++i) for (int j = -5; j <= 5; ++j) box.push_back({ 0.2f * float(i), 0.1f * float(k), 0.2f * float(j) });
    CHECK(of(box) < 0.06f);
    // seated: on level ground its belly is on the ground; never higher than its own rule puts it; on a slope a part always shows
    CHECK(rockrule::belly_seat(10.0f, 10.0f, 10.0f, 0.4f, 1.4f) == Catch::Approx(9.6f));
    CHECK(rockrule::belly_seat(9.0f, 10.0f, 10.0f, 0.4f, 1.4f) == 9.0f);
    for (float drop = 0.0f; drop < 3.0f; drop += 0.1f) CHECK(rockrule::belly_seat(10.0f, 10.0f - drop, 10.0f, 0.4f, 1.4f) + 1.4f >= 10.199f);
}
