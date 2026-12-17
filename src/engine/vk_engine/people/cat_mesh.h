#pragma once
#include "cat_rig.h"
#include <cstdint>
#include <fstream>
#include <string_view>
#include <vector>

namespace vibe::street_cats {
// CAT2 little-endian layout written by tools/cats/make_street_cat.py.
// Coat RGB and roughness share a word. Sub-millimetre bind coordinates
// stay fixed to the skin when the cat moves.
struct Sample {
    Vec p,n;
    uint8_t a,b,blend,pad;
    uint32_t coat[3];
};
static_assert(sizeof(Sample)==40);

struct Model {
    struct Level {
        std::vector<Sample> samples;
        std::vector<uint32_t> indices;
        uint32_t start=0;
    };
    std::array<Level,3> levels;
    bool read(std::istream& f) {
        char header[4];
        if (!f.read(header,4) || std::string_view(header,4)!="CAT2") return false;
        uint32_t offset=0;
        for (auto& level:levels) {
            uint32_t nv,ni;
            if (!f.read(reinterpret_cast<char*>(&nv),4) || !f.read(reinterpret_cast<char*>(&ni),4) ||
                !nv || nv>200000 || !ni || ni>900000 || ni%3 || (offset && nv>levels[0].samples.size())) return false;
            level.start=offset;
            offset+=ni;
            level.samples.resize(nv);
            level.indices.resize(ni);
            if (!f.read(reinterpret_cast<char*>(level.samples.data()),sizeof(Sample)*nv) ||
                !f.read(reinterpret_cast<char*>(level.indices.data()),4*ni)) return false;
            for (const Sample& v:level.samples)
                if (v.a>=31 || v.b>=31 || !(glm::dot(v.p,v.p)<1.f) || !(glm::dot(v.n,v.n)<1.1f)) return false;
            for (uint32_t i:level.indices) if (i>=nv) return false;
        }
        return true;
    }
    bool load() {
        for (auto path:{"assets/character/street_cat.bin","../assets/character/street_cat.bin"}) {
            std::ifstream f(path,std::ios::binary);
            if (f) return read(f);
        }
        return false;
    }
};

inline Vec deform(const Sample& v,const Skeleton& m) {
    const auto a=point(m[v.a],v.p);
    return v.blend ? glm::mix(a,point(m[v.b],v.p),v.blend/255.f) : a;
}
} // namespace vibe::street_cats
