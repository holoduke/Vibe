#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <vector>

namespace vibe::canopy {

// The final block of the two tree atlases is a repeating stand viewed
// from above. Its 32 texel gutters also wrap at mip 5. terrain_canopy.glsl
// samples this block from the far landscape, outside the instance pool.
constexpr int block = 768, border = 32, span = block - 2*border;
constexpr int rows(int trees, int columns) { return trees / columns + 1; }
constexpr int wrap(int x) { return (x % span + span) % span; }
struct Crown { int row; float height; bool broadleaf; };

// Stamp actual overhead views of the local species. Keep the highest
// opaque crown at each texel, including where a group crosses an edge.
// RGB is already sRGB in the source. Auxiliary RG stores the outward
// direction, B is height, A the deciduous fraction after mip filtering.
inline void bake(int width, int height, std::vector<unsigned char>& rgb,
                 std::vector<unsigned char>& aux, const std::vector<Crown>& trees) {
    if (trees.empty()) return;
    auto dst = [=](int x, int z) -> size_t {
        return 4 * (size_t(height-block+z)*width + width-block+x);
    };
    uint32_t seed = 0x51634a2bu;
    auto unit = [&]() {
        seed = 1664525u * seed + 1013904223u;
        return float(seed >> 8) * (1.f / 16777216.f);
    };
    auto byte = [](float x) { return static_cast<unsigned char>(std::clamp(x,0.f,1.f)*255.f + .5f); };
    // The highest mips average several trees into one pixel. Group
    // neighbours by species and vigour so a stand keeps its lit edge,
    // shaded side and small openings as leaf detail averages out.
    struct Grove { float x,z,scale; bool broadleaf; };
    constexpr int groups = 12;
    Grove groves[groups][groups];
    for (auto& row : groves) for (auto& g : row)
        g = {.15f+.70f*unit(),.15f+.70f*unit(),.7f+.67f*unit(),unit()<.38f};
    constexpr int grid = 49;
    for (int j=0; j<grid; ++j) for (int i=0; i<grid; ++i) {
        const float cx = (float(i)+1.4f*unit()-.2f)*span/grid;
        const float cz = (float(j)+1.4f*unit()-.2f)*span/grid;
        const float gx = cx*groups/span, gz = cz*groups/span;
        const int ax = int(std::floor(gx)), az = int(std::floor(gz));
        float near2 = 10.f, dx = 0.f, dz = 0.f;
        const Grove* nearest = &groves[0][0];
        for (int b=az-1;b<=az+1;++b) for (int a=ax-1;a<=ax+1;++a) {
            const auto& g = groves[(b+groups)%groups][(a+groups)%groups];
            const float x = gx-a-g.x, z = gz-b-g.z, d2 = x*x+z*z;
            if (d2 < near2) { near2=d2; nearest=&g; dx=x; dz=z; }
        }
        size_t pick = size_t(unit()*trees.size()) % trees.size();
        if (unit() < .86f)
            for (int n=0;n<5 && trees[pick].broadleaf != nearest->broadleaf;++n)
                pick = size_t(unit()*trees.size()) % trees.size();
        const auto& tree = trees[pick];
        const float vigour = nearest->scale * std::clamp(1.34f-1.6f*near2,.48f,1.3f);
        const float h = std::clamp(tree.height*(.84f+.32f*unit())*vigour,6.f,27.f);
        const int radius = int(h*1.25f + 1.f);
        // The middle four of the 8x8 octahedral views look down.
        const int sx = (tree.row%(width/block))*block + (3+int(unit()*2))*96;
        const int sz = (tree.row/(width/block))*block + (3+int(unit()*2))*96;
        for (int z=int(cz)-radius; z<=int(cz)+radius; ++z)
            for (int x=int(cx)-radius; x<=int(cx)+radius; ++x) {
                const float u = (float(x)+.5f-cx)/radius, v = (float(z)+.5f-cz)/radius;
                if (u*u+v*v >= 1.f) continue;
                const size_t p = 4*(size_t(sz+int(48.f*(1.f+v)))*width+sx+int(48.f*(1.f+u)));
                if (rgb[p+3] < 60) continue;
                const size_t o = dst(border+wrap(x),border+wrap(z));
                const auto top = byte(h/28.f * (float(aux[p+2])/255.f));
                if (top <= aux[o+2]) continue;
                std::copy_n(rgb.data()+p,4,rgb.data()+o);
                aux[o] = byte(.5f+.82f*u+.52f*dx);
                aux[o+1] = byte(.5f+.82f*v+.52f*dz);
                aux[o+2] = top;
                aux[o+3] = tree.broadleaf ? 255 : 0;
            }
    }
    for (int z=0; z<block; ++z) for (int x=0; x<block; ++x) {
        const size_t o = dst(x,z), p = dst(border+wrap(x-border),border+wrap(z-border));
        if (p == o) continue;
        std::copy_n(rgb.data()+p,4,rgb.data()+o);
        std::copy_n(aux.data()+p,4,aux.data()+o);
    }
}

// Only the stand is filtered as a layer with fractional coverage. Individual
// tree cards keep their straight colour and the padding around cutout leaves.
// Run after the last height comparison, also for the raw cached atlas.
inline void prepare_for_filtering(int width, int height, std::vector<unsigned char>& rgb,
                                  std::vector<unsigned char>& aux) {
    if (width < block || height < block) return;
    // The texture is sRGB. Multiply in the linear space used for filtering.
    static const auto weighted = [] {
        std::array<std::array<unsigned char, 256>, 256> lut{};
        for (int c = 0; c < 256; ++c) {
            const float s = c / 255.f;
            const float linear = s <= .04045f ? s / 12.92f : std::pow((s + .055f) / 1.055f, 2.4f);
            for (int a = 0; a < 256; ++a) {
                const float v = linear * (a / 255.f);
                const float encoded = v <= .0031308f ? 12.92f * v : 1.055f * std::pow(v, 1.f / 2.4f) - .055f;
                lut[a][c] = static_cast<unsigned char>(encoded * 255.f + .5f);
            }
        }
        return lut;
    }();
    for (int z = height - block; z < height; ++z) {
        for (int x = width - block; x < width; ++x) {
            const size_t p = 4 * (size_t(z) * width + x);
            const int a = rgb[p+3];
            for (int k = 0; k < 3; ++k) {
                rgb[p+k] = weighted[a][rgb[p+k]];
                aux[p+k] = static_cast<unsigned char>((aux[p+k] * a + 127) / 255);
            }
            // BA = total and deciduous height, so a single filtered sample
            // also gives the winter fraction at the offset shadow position.
            aux[p+3] = aux[p+3] ? aux[p+2] : 0;
        }
    }
}

} // namespace vibe::canopy
