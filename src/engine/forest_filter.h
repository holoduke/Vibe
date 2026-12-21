#pragma once

#include "engine/forest_canopy.h"
#include <glm/vec3.hpp>

namespace vibe::forest_filter {

// One curve for the 64 baked views of a tree. Match the area of its silhouette
// after filtering, rather than tuning a global cut to the densest trees.
struct Coverage {
    std::array<unsigned,256> histogram{};
    unsigned area = 0;

    // Four bilinear samples at quarter-texel offsets. Each contributes
    // one quarter of the centre texel's area to the target silhouette.
    void add(unsigned a, unsigned b, unsigned c, unsigned d) {
        area += a;
        ++histogram[(9*a+3*b+3*c+d+8)/16];
    }
    unsigned cut() const {
        if (!area) return 27;
        // 5 bits per mip, in steps of 3/255 from 48 to 141. Leave the
        // close mesh handoff intact and bound expansion of sparse trees.
        const unsigned target = (area+127)/255;
        unsigned count = 0, best = 0, error = ~0u;
        for (int a = 255; a >= 48; --a) {
            count += histogram[a];
            if (a > 141 || a%3) continue;
            const unsigned delta = count > target ? count-target : target-count;
            if (delta < error) { error = delta; best = unsigned(a-48)/3; }
        }
        return best;
    }
};

// veg_oct_dec in veg_leaf.glsl. Averaging the encoded bytes directly can
// point a downward-facing leaf straight up across an octahedral fold.
inline glm::vec3 decode(unsigned r, unsigned g) {
    float x = float(r)*(2.f/255.f)-1.f, z = float(g)*(2.f/255.f)-1.f;
    float y = 1.f-std::abs(x)-std::abs(z), t = std::max(-y,0.f);
    x += x >= 0.f ? -t : t;
    z += z >= 0.f ? -t : t;
    return glm::vec3(x,y,z) * (1.f/std::sqrt(x*x+y*y+z*z));
}

inline void surface(uint8_t* out, const uint8_t* a, const uint8_t* b,
                    unsigned w0, unsigned w1, unsigned w2, unsigned w3) {
    const unsigned sum = w0+w1+w2+w3;
    if (!sum) {  // Keep the baker's padding for bilinear taps in empty space.
        for (int i=0; i<4; ++i) out[i] = uint8_t((a[i]+a[i+4]+b[i]+b[i+4]+2)/4);
        return;
    }
    static const auto unit = [] {
        std::vector<glm::vec3> lut(65536);
        for (unsigned i=0; i<65536; ++i) lut[i] = decode(i%256,i/256);
        return lut;
    }();
    const auto normal = [](const uint8_t* p) { return unit[p[0]+256*p[1]]; };
    glm::vec3 n = normal(a)*float(w0)+normal(a+4)*float(w1)+normal(b)*float(w2)+normal(b+4)*float(w3);
    const float len = std::abs(n.x)+std::abs(n.y)+std::abs(n.z);
    if (len < .001f*float(sum)) {
        // Opposing normals cancel. Use a real covered sample.
        const uint8_t* p = w0 ? a : w1 ? a+4 : w2 ? b : b+4;
        out[0] = p[0]; out[1] = p[1];
    } else {
        n *= 1.f/len;
        const float x = n.y >= 0.f ? n.x : std::copysign(1.f-std::abs(n.z), n.x);
        const float z = n.y >= 0.f ? n.z : std::copysign(1.f-std::abs(n.x), n.z);
        out[0] = uint8_t(128.f+127.5f*x);
        out[1] = uint8_t(128.f+127.5f*z);
    }
    for (int i=2; i<4; ++i)
        out[i] = uint8_t((w0*a[i]+w1*a[i+4]+w2*b[i]+w3*b[i+4]+sum/2)/sum);
}

struct Mips {
    int levels = 0;
    std::vector<unsigned> curves;
};

// Append the mip chain to the original RGBA8 auxiliary atlas on the bake
// worker. Only individual tree views store octahedral normals. The overhead
// stand is already premultiplied and requires ordinary box filtering.
inline Mips build(int w, int h, int trees, const std::vector<uint8_t>& color, std::vector<uint8_t>& aux) {
    constexpr int block = canopy::block;
    if (w<=0 || h<=0 || w%block || h%block || trees<=0 || trees >= (w/block)*(h/block) ||
        aux.size()!=size_t(w)*h*4 || color.size()!=aux.size()) return {};
    const int columns = w/block;
    size_t bytes = aux.size();
    int levels = 1;
    for (int x=w, y=h; x>1 || y>1; ++levels) {
        x = std::max(1,x/2); y = std::max(1,y/2);
        bytes += size_t(x)*y*4;
    }
    aux.resize(bytes);
    std::vector<uint8_t> alpha(size_t(w/2)*(h/2));
    Mips mips{levels, std::vector<unsigned>(trees)};
    size_t start = 0;
    for (int l=1; l<levels; ++l) {
        const int dw = std::max(1,w/2), dh = std::max(1,h/2);
        const uint8_t* src = aux.data()+start;
        start += size_t(w)*h*4;
        uint8_t* dst = aux.data()+start;
        const int side = block >> std::min(l,5);
        for (int y=0; y<dh; ++y) {
            const size_t top = size_t(2*y)*w, bottom = top+(h>1 ? w : 0);
            const int row = y/side*columns;
            for (int x=0; x<dw; ++x) {
                const size_t i = top+2*x, j = bottom+2*x, k = size_t(y)*dw+x;
                const uint8_t *a = src+4*i, *b = src+4*j;
                uint8_t* out = dst+4*k;
                if (l>4 || row+x/side>=trees) {
                    const int dx = w>1 ? 4 : 0;
                    for (int c=0; c<4; ++c) out[c] = uint8_t((a[c]+a[c+dx]+b[c]+b[c+dx]+2)/4);
                    continue;
                }
                // Raster order permits reducing the coverage plane in place.
                const auto weight = [&](size_t p) -> unsigned { return l==1 ? color[4*p+3] : alpha[p]; };
                unsigned p = weight(i), q = weight(i+1), r = weight(j), s = weight(j+1);
                alpha[k] = uint8_t((p+q+r+s+2)/4);
                surface(out,a,b,p,q,r,s);
            }
        }
        if (l>=2 && l<=4) {
            const int tile = side/8;
            for (int t=0; t<trees; ++t) {
                Coverage stats;
                const int ox = (t%columns)*side, oy = (t/columns)*side;
                for (int y=0; y<side; ++y) {
                    // Clamp both axes to this view, including its outer
                    // half texels. Adjacent tiles look in other directions.
                    const auto* mid = alpha.data()+size_t(oy+y)*dw+ox;
                    const auto* up = mid-(y%tile ? dw : 0);
                    const auto* down = mid+((y+1)%tile ? dw : 0);
                    for (int x=0; x<side; ++x) {
                        const int lft = x-(x%tile ? 1 : 0);
                        const int rgt = x+((x+1)%tile ? 1 : 0);
                        stats.add(mid[x],mid[lft],up[x],up[lft]);
                        stats.add(mid[x],mid[rgt],up[x],up[rgt]);
                        stats.add(mid[x],mid[lft],down[x],down[lft]);
                        stats.add(mid[x],mid[rgt],down[x],down[rgt]);
                    }
                }
                mips.curves[t] |= stats.cut() << (5*(l-2));
            }
        }
        w=dw; h=dh;
    }
    return mips;
}

// Exact in float for every atlas row. Zero fraction selects classic filtering.
inline float tag(unsigned curve) { return float(curve+1)*(1.f/131072.f); }

} // namespace vibe::forest_filter
