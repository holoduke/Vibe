#pragma once
#include "../../shaders/forest_surface_index.glsl"
#include <cstddef>
#include <vector>

namespace vibe::forest_omm {

// For each 32 microtriangles store a coverage word and the offset of its
// first covered sample. A hit needs one header, a popcount and one word.
// The original opacity stream remains in traversal order. These data are
// in barycentric row order, shared by both kinds of bottom-level structure.
struct CrownSurfaces {
    struct Block { uint mask, first; };
    std::vector<Block> blocks;
    std::vector<uint> samples;

    static uint encode(const uint8_t* rgb, const uint8_t* aux) {
        // RGB555 in the atlas's sRGB encoding, one leaf/bark bit and both
        // bytes of the Y-up octahedral normal. Reserve zero for a hole.
        auto q = [](uint c) { return (c*31u+127u)/255u; };
        return std::max(1u, q(rgb[0]) | (q(rgb[1])<<5) | (q(rgb[2])<<10) |
                            (uint(aux[3]>=128)<<15) | (uint(aux[0])<<16) | (uint(aux[1])<<24));
    }

    void append(const std::vector<uint>& raster) {
        for (size_t i=0; i<raster.size(); i+=32) {
            Block block{0, uint(samples.size())};
            const size_t count = std::min<size_t>(32,raster.size()-i);
            for (size_t j=0; j<count; ++j) {
                const auto word = raster[i+j];
                if (!word) continue;
                block.mask |= 1u << j;
                samples.push_back(word);
            }
            blocks.push_back(block);
        }
    }
};

} // namespace vibe::forest_omm
