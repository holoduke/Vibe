// CPU geometry audit. See docs/FOREST_PERFORMANCE.md for build and interpretation.
#include "engine/world_props.h"
#include "engine/veg_lod.h"
#include "engine/render_budget.h"
#include <glm/geometric.hpp>
#include "engine/veg_root_lod.h"
#include <iterator>
#include <cmath>
#include <cstdio>

using namespace vibe;
namespace {
constexpr int distances[] = {25, 50, 100, 150, 200, 300, 450, 600};
constexpr float details[] = {0.03f, 0.055f, 0.09f, 0.22f, 0.5f, 0.7f, 1.0f};
constexpr int phases = 64;
struct Group {
    int count = 0;
    double buckets[veglod::kDrawBuckets]{};
    double submitted[2][std::size(distances)]{};
    double traced[2][2][std::size(distances)]{};
    double area[2][std::size(details)]{};
};

// A uniformly planted disc. Weight five-metre rings by their area and
// sample each at 256 stable ranks. Include both draws during a handoff.
// The projected card disc estimates potential pixel work before occlusion.
struct Stand {
    double planted = 0, visible = 0, triangles = 0, cards = 0, card_pixels = 0;

    double flat_cards = 0, flat_pixels = 0, blend_pixels = 0;

    void add(float radius, const int* tris, float bias, float crossover, bool split) {
        const float ref = veglod::pixels_per_radian(1080);
        const float actual = 1080.f * 0.5f * (16.f / 9.f);
        const float last_pixel = veglod::tree_pixels(1080, -16.f / 9.f, bias, false);
        for (float d = 10; d < 3800; d += 5) {
            const float r = radius * (1.f + .35f * veglod::smoothstep(1500.f, 3200.f, d)) + .6f;
            for (int i = 0; i < 256; ++i) {
                const float rank = (i + .5f) / 256, phase = (i + .5f) * .32473f;
                const float keep = veglod::fract((i + .5f) * .6180339887f);
                const float presence = std::min(veglod::presence_reach(veglod::home_reach(rank), d),
                                                veglod::tree_presence(keep, r * last_pixel / d, d, 3800.f));
                planted += d;
                if (veglod::hide_steps(presence) == 32) continue;
                visible += d * presence;
                const float px = veglod::screen_px(r, d, ref * bias, phase);
                const float detail = veglod::tree_detail(px, false, 1.f, float(tris[0]));
                const auto pair = veglod::card_blend(px, crossover * bias, true, true, detail);
                if (pair.mesh) {
                    int b = veglod::draw_bucket(detail);
                    if (split) b = veglod::root_bucket(b, d, r, 1.f, ref, veglod::inst_dither(phase));
                    triangles += d * tris[b];
                }
                if (pair.card) {
                    triangles += d * 2;
                    cards += d;
                    const double pixels = 3.14159 * r * r * actual * actual / d;
                    card_pixels += pixels;
                    if (pair.mesh) blend_pixels += pixels;
                    if (d >= veglod::kFlatCardDistance) {
                        flat_cards += d;
                        flat_pixels += pixels;
                    }
                }
            }
        }
    }
};

// Match the filtered index ranges built by vegetation.cpp.
int triangles(const game::LevelMesh& m, int b) {
    if (!veglod::bucket_filtered(b)) return int(m.idx.size() / 3);
    int count = 0;
    for (size_t t = 0; t < m.idx.size(); t += 3) {
        float priority = -1;
        for (int j = 0; j < 3; ++j) {
            const auto& v = m.verts[m.idx[t + j]];
            priority = std::max(priority, veglod::element_priority(v.u, v.v));
        }
        count += priority <= veglod::kDrawDetail[b];
    }
    return count;
}

// One-sided leaf triangle area after vertex growth. Ignores alpha and overlap.
double area(const game::LevelMesh& m, float d, bool revised, bool tree) {
    d = std::floor(d * 1023) / 1023;
    double result = 0;
    for (size_t t = m.card_index_start; t < m.idx.size(); t += 3) {
        const auto& a = m.verts[m.idx[t]];
        const auto& b = m.verts[m.idx[t+1]];
        const auto& c = m.verts[m.idx[t+2]];
        const float p = veglod::element_priority(a.u, a.v);
        float ramp = std::min(0.03f + 0.25f * p, 0.008f + 0.5f * p);
        if (revised && tree) ramp = std::min(0.023f + 0.185f * p, 0.006f + 0.435f * p);
        const float g = std::clamp((d - p) / ramp, 0.f, 1.f);
        result += 0.5 * glm::length(glm::cross(b.p-a.p, c.p-a.p)) * g*g / std::max(d, 0.03f);
    }
    return result;
}
}

int main() {
    Group groups[3]{};
    Stand stands[3]{};
    for (const auto& a : build_veg_archetypes(0xF0E57)) {
        if (a.species < 0 || a.species >= 3 || a.garden >= 0 || a.dead) continue;
        Group& group = groups[a.species];
        ++group.count;
        int tris[veglod::kDrawBuckets];
        const bool split = a.species < 2 && veglod::root_lod_enabled();
        for (int b = 0; b < veglod::kDrawBuckets; ++b) {
            tris[b] = triangles(a.lods[veglod::bucket_mesh(b)], b);
            if (split && b == 1) {
                const auto& full = a.lods[0];
                const auto& mid = a.lods[1];
                const auto n = uint32_t(full.verts.size());
                const auto mix = veglod::medium_roots(full.idx, mid.idx, n, mid.rt_index_start,
                    [&](uint32_t i) { return i < n ? full.verts[i].v : mid.verts[i-n].v; });
                tris[b] = int(mix.indices.size() / 3);
            }
            group.buckets[b] += tris[b];
        }
        for (int k = 0; k < 2; ++k) {
            for (size_t j = 0; j < std::size(details); ++j)
                group.area[k][j] += area(a.lods[veglod::detail_bucket(details[j])], details[j], k != 0, a.species < 2);
            const float scale = k ? 0.5f : 1.f;
            const float bias = 1.5f * (0.25f + 0.75f * scale);
            if (a.species < 2) {
                stands[k].add(a.radius, tris, bias, 24.f, split);
                // The shipped settings use a different crossover and LOD bias.
                if (k == 1) stands[2].add(a.radius, tris, 0.25f + 0.75f * scale, 36.f, split);
            }
            for (size_t j = 0; j < std::size(distances); ++j) {
                for (int i = 0; i < phases; ++i) {
                    const float phase = (i + 0.5f) / (phases * 2.7182818f);
                    const float px = veglod::screen_px(a.radius + 0.6f, distances[j], veglod::pixels_per_radian(1080) * bias, phase);
                    const float d = veglod::tree_detail(px, a.species == 2, 1.f, float(tris[0]));
                    // Cold pick, unit scale, equal archetype weighting. Count the
                    // triangles of each referenced BLAS, excluding untraced roots.
                    for (int medium = 0; medium < 2; ++medium) {
                        auto level = render::canopy_level(veglod::detail_bucket(d), -1,
                            distances[j] - (a.radius + 0.6f), px, medium && a.species < 2);
                        const auto& m = a.lods[level];
                        const size_t start = std::min<size_t>(m.rt_index_start, std::min<size_t>(m.idx.size(), m.card_index_start));
                        group.traced[k][medium][j] += (m.idx.size() - start) / 3;
                    }
                    const auto blend = veglod::card_blend(px, 24 * bias, a.species < 2, a.species < 2, d);
                    int bucket = veglod::draw_bucket(d);
                    if (split) bucket = veglod::root_bucket(bucket, distances[j], a.radius + 0.6f, 1.f,
                                                           veglod::pixels_per_radian(1080), veglod::inst_dither(phase));
                    group.submitted[k][j] += (blend.mesh ? tris[bucket] : 0) + (blend.card ? 2 : 0);
                }
            }
        }
    }
    for (int s = 0; s < 3; ++s) {
        const Group& g = groups[s];
        if (!g.count || !g.area[0][std::size(details)-1]) return 1;
        std::printf("species %d n=%d buckets", s, g.count);
        for (double v : g.buckets) std::printf(" %.0f", v / g.count);
        for (int k = 0; k < 2; ++k) {
            std::printf("\n  scale %.1f", k ? 0.5 : 1.);
            for (size_t j = 0; j < std::size(distances); ++j)
                std::printf(" %dm=%.0f", distances[j], g.submitted[k][j] / (g.count * phases));
            std::printf("\n  RT old/new");
            for (size_t j = 0; j < std::size(distances); ++j)
                std::printf(" %dm=%.0f/%.0f", distances[j], g.traced[k][0][j] / (g.count * phases),
                            g.traced[k][1][j] / (g.count * phases));
            std::printf("\n  area %s", k ? "new" : "old");
            for (size_t j = 0; j < std::size(details); ++j)
                std::printf(" %.3f=%.1f%%", details[j], 100 * g.area[k][j] / g.area[0][std::size(details)-1]);
        }
        std::puts("");
    }
    for (size_t k = 0; k < std::size(stands); ++k) {
        const auto& g = stands[k];
        if (!g.planted || !g.card_pixels || !g.cards) return 1;
        std::printf("Disc scale %.1f %s per planted tree: visible %.4f, tris %.2f, cards %.4f, card disc pixels %.2f\n",
                    k ? 0.5 : 1., k == 2 ? "36px bias 1" : "24px bias 1.5",
                    g.visible / g.planted, g.triangles / g.planted, g.cards / g.planted, g.card_pixels / g.planted);
        std::printf("  Flat depth %.1f%% of cards, %.1f%% of card area. Mesh overlap %.1f%% of card area.\n",
                    100 * g.flat_cards / g.cards, 100 * g.flat_pixels / g.card_pixels, 100 * g.blend_pixels / g.card_pixels);
    }
}
