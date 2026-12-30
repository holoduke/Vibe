#pragma once
#include <glm/glm.hpp>
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>

namespace vibe::terrain_accel {
// Two bits per cell (any stream, river). Rasterise expanded segment bounds
// only when stream geometry changes. Outside the table use the original path.
template<int Cell, int Origin> struct WaterCells {
    static constexpr int side = 64;
    static constexpr float cell = float(Cell);
    static constexpr int origin = Origin;
    static constexpr unsigned river = 2;
    std::array<glm::uvec4, side*side/64> mask{};
    static int index(float x) { return int(std::floor(x/cell))-origin; }
    void add(glm::vec2 a, glm::vec2 b, float radius, unsigned bit) {
        const glm::vec2 lo = glm::min(a,b)-radius, hi = glm::max(a,b)+radius;
        for (int z=std::max(index(lo.y),0); z<=std::min(index(hi.y),side-1); ++z)
            for (int x=std::max(index(lo.x),0); x<=std::min(index(hi.x),side-1); ++x)
                mask[z][x/16] |= bit << (2*(x%16));
    }
    unsigned at(float x, float z) const {
        const int i=index(x), j=index(z);
        if (i<0 || j<0 || i>=side || j>=side) return ~0u;
        return (mask[j][i/16] >> (2*(i%16))) & 3u;
    }
};

using WaterGrid = WaterCells<64, -16>;
using FarWaterGrid = WaterCells<256, -32>;      // round it: the long river to the border range (hydro_far)

// Min/max in metres, finest cells 256 m. Missing cells cannot establish
// a bound. These are sample bounds and must never reject a ray by themselves.
struct Heights {
    static constexpr int side=16, count=341; // 16² + 8² + 4² + 2² + 1
    std::array<glm::vec2,count> range{};
    // The highest of the land within `reach` of `at`, `origin` being the first cell's corner. 1e9: not known (a missing cell, or out of the window).
    float top(glm::vec2 origin, glm::vec2 at, float reach) const {
        const glm::ivec2 a(glm::floor((at-reach-origin)/256.f)), b(glm::floor((at+reach-origin)/256.f));
        if (a.x<0 || a.y<0 || b.x>=side || b.y>=side) return 1e9f;
        float hi=-1e9f;
        for (int y=a.y;y<=b.y;++y) for (int x=a.x;x<=b.x;++x) {
            const glm::vec2 c=range[size_t(y*side+x)];
            if (c.x>c.y) return 1e9f;
            hi=std::max(hi,c.y);
        }
        return hi;
    }
    void reduce() {
        int base=0;
        for (int n=side;n>1;n/=2) {
            int dst=base+n*n;
            for (int y=0;y<n;y+=2) for (int x=0;x<n;x+=2) {
                glm::vec2 b(1e9f,-1e9f);
                for (int j : {0,1,n,n+1}) {
                    auto child=range[base+y*n+x+j];
                    if (child.x>child.y) { b={1,-1}; break; }
                    b.x=std::min(b.x,child.x);
                    b.y=std::max(b.y,child.y);
                }
                range[dst++]=b;
            }
            base+=n*n;
        }
    }
};
}
