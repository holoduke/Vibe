#pragma once
#include "../../shaders/forest_surface_index.glsl"
#include <cstddef>
#include <vector>
#include <cmath>
#include <algorithm>
#include <cstdint>

namespace vibe::forest_omm {

// For each 32 microtriangles store a coverage word and the offset of its
// first covered sample. A hit needs a header, popcount and two words.
// The original opacity stream remains in traversal order. These data are
// in barycentric row order, shared by both kinds of bottom-level structure.
struct CrownSurfaces {
    struct Block { uint mask, first; };
    std::vector<Block> blocks;
    std::vector<uint> samples;

    // Two 10-bit wrap/clamp coordinates, 4 bits for the source material,
    // 8 bits for local visibility. Zero is reserved for old colour-only views.
    std::vector<uint> materials;
    struct Reverse { uint surface=0, material=0; };
    struct Source { uint material=0; Reverse reverse{}; };
    std::vector<Reverse> reverse;
    static uint pack(float u, float v, unsigned kind, float visibility) {
        auto q = [](float t, unsigned limit) {
            return unsigned(std::clamp(t,0.f,1.f)*float(limit)+.5f);
        };
        return q(u,1023) | (q(v,1023)<<10) | ((kind&15u)<<20) | (q(visibility,255)<<24);
    }

    // Horizon estimate at three radii on the actual winning surface.
    // Reject the back side of disconnected crowns across large depth steps.
    static float openness(const float* depth,int side,int x,int y,float pitch) {
        float total = 0.f;
        const float z = depth[y*side+x];
        if (!(pitch>0.f && z > -1e29f)) return 1.f;
        for (int j=-1;j<=1;++j) for (int i=-1;i<=1;++i) {
            if (!(i||j)) continue;
            float peak = 0.f;
            for (int r : {2,5,11}) {
                int a=x+r*i, b=y+r*j;
                if (a<0||b<0||a>=side||b>=side) continue;
                float rise = depth[b*side+a]-z;
                if (!(rise>0.f && rise<32.f*pitch)) continue;
                float t=rise/(pitch*float(r)*(i&&j?1.414214f:1.f));
                peak=std::max(peak,t/std::sqrt(t*t+1.f));
            }
            total += peak;
        }
        return 1.f-total*(.72f/8.f);
    }

    static uint encode(const uint8_t* rgb, const uint8_t* aux) {
        // RGB555 in the atlas's sRGB encoding, one leaf/bark bit and both
        // bytes of the Y-up octahedral normal. Reserve zero for a hole.
        auto q = [](uint c) { return (c*31u+127u)/255u; };
        return std::max(1u, q(rgb[0]) | (q(rgb[1])<<5) | (q(rgb[2])<<10) |
                            (uint(aux[3]>=128)<<15) | (uint(aux[0])<<16) | (uint(aux[1])<<24));
    }

    void append(const std::vector<uint>& raster, const std::vector<uint>& source = {},
                const std::vector<Reverse>& opposite = {}) {
        for (size_t i=0; i<raster.size(); i+=32) {
            Block block{0, uint(samples.size())};
            const size_t count = std::min<size_t>(32,raster.size()-i);
            for (size_t j=0; j<count; ++j) {
                const auto word = raster[i+j];
                if (!word) continue;
                block.mask |= 1u << j;
                samples.push_back(word);
                materials.push_back(source.empty()?0u:source[i+j]);
                const Reverse back=opposite.empty()?Reverse{}:opposite[i+j];
                reverse.push_back(back.surface ? back : Reverse{word,materials.back()});
            }
            blocks.push_back(block);
        }
    }
};

} // namespace vibe::forest_omm
