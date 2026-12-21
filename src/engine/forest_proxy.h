#pragma once
#include "engine/leaf_coverage.h"
#include "engine/forest_surface.h"
#include <glm/vec3.hpp>
#include <glm/vec4.hpp>
#include <array>
#include <algorithm>
#include <cstdint>
#include <vector>

namespace vibe { struct VegArchetype; struct VegImpostorAtlas; }
namespace vibe::forest_omm {

void prepare_crowns(const std::vector<VegArchetype>& trees, const VegImpostorAtlas& atlas);

// For a distant ray, two side views and a view from above stand in for
// the whole crown. Each rectangle has the same two-triangle topology as
// the leaf cards. Atlas y grows down here, unlike the leaf UVs.
struct CrownBake {
    static constexpr uint32_t triangles = 6;
    std::vector<int> first;              // first proxy triangle by archetype, -1 if unavailable
    std::vector<glm::vec3> positions;     // non-indexed, three corners per mask
    std::vector<uint8_t> bytes;
    CrownSurfaces surfaces;
    std::array<glm::vec4,3> axes{};
    struct Sample { uint32_t raster, pixel[2]; };
    std::vector<Sample> pattern;
    unsigned pattern_tile=0;

    // Atlas addressing depends on resolution and traversal order alone.
    // Reuse it across both triangle halves and all species/views.
    void prepare_pattern(unsigned tile,unsigned subdivision) {
        const unsigned n=1u<<(2*subdivision);
        if (pattern_tile==tile && pattern.size()==n) return;
        pattern.resize(n);
        pattern_tile=tile;
        for (unsigned i=0;i<n;++i) {
            float corners[3][2];
            ommlod::micro2bary(i,subdivision,corners);
            const float u=(corners[0][0]+corners[1][0]+corners[2][0])/3.f;
            const float v=(corners[0][1]+corners[1][1]+corners[2][1])/3.f;
            pattern[i].raster=forest_surface_index(u,v,1u<<subdivision);
            auto texel=[tile](float t){return std::min(tile-1,unsigned(t*tile));};
            pattern[i].pixel[0]=texel(v)*tile+texel(u+v);
            pattern[i].pixel[1]=texel(u+v)*tile+texel(u);
        }
    }

    // Fixed stochastic coverage. Never seed this with frame or instance ID:
    // all streamed copies and both ray queues share a mask.
    static bool occupied(unsigned alpha, uint32_t seed) {
        seed ^= seed >> 16;
        seed *= 0x7feb352du;
        seed ^= seed >> 15;
        seed *= 0x846ca68bu;
        seed ^= seed >> 16;
        return (seed >> 8) % 255u < alpha;
    }

    bool add_view(const glm::vec3& centre, const glm::vec3& right, const glm::vec3& up,
                  const uint8_t* rgba, unsigned width, unsigned tile, unsigned subdivision, uint32_t seed,
                  const uint8_t* aux = nullptr, const CrownSurfaces::Source* source = nullptr) {
        if (!rgba || !tile || tile > width || subdivision < 2 || subdivision > 9) return false;
        const glm::vec3 tl = centre-right+up, tr = centre+right+up;
        const glm::vec3 bl = centre-right-up, br = centre+right-up;
        positions.insert(positions.end(), {tl,tr,br, tl,br,bl});
        const unsigned n = 1u << (2*subdivision);
        const size_t start = bytes.size();
        bytes.resize(start + 2 * (n/4));
        std::vector<uint32_t> raster(aux ? 2*n : 0);
        std::vector<uint32_t> attributes(aux && source ? 2*n : 0);
        std::vector<CrownSurfaces::Reverse> opposite(attributes.size());
        unsigned hits = 0;
        prepare_pattern(tile,subdivision);
        for (unsigned i=0; i<n; ++i) {
            const uint32_t index=pattern[i].raster;
            for (unsigned odd=0; odd<2; ++odd) {
                unsigned x=pattern[i].pixel[odd]%tile;
                unsigned y=pattern[i].pixel[odd]/tile;
                const size_t pixel = (size_t(y)*width+x)*4;
                if (!occupied(rgba[pixel+3], seed + i*2 + odd)) continue;
                if (aux) raster[odd*n+index] = CrownSurfaces::encode(rgba+pixel,aux+pixel);
                if (aux && source) {
                    const auto& pixelSource=source[y*tile+x];
                    attributes[odd*n+index]=pixelSource.material;
                    opposite[odd*n+index]=pixelSource.reverse;
                }
                bytes[start + odd*(n/4) + i/4] |= uint8_t(1u << (2*(i%4))); // opaque
                ++hits;
            }
        }
        // Blank/missing and solid fallback tiles must never turn into ray geometry.
        if (!hits || hits == 2*n) {
            positions.resize(positions.size()-6);
            bytes.resize(start);
            return false;
        }
        if (aux) surfaces.append(raster,attributes,opposite);
        return true;
    }
};

// Only the three projections used by ray proxies, owned by the atlas worker.
inline std::vector<CrownSurfaces::Source> source_tiles;
inline CrownBake crowns; // written on the leaf worker, consumed after its future joins
} // namespace vibe::forest_omm
