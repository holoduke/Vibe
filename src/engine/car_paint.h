#pragma once

#include <glm/vec3.hpp>
#include <algorithm>
#include <cstddef>
#include <vector>

namespace vibe::car_paint {

constexpr int solid=-6, metallic=-13, satin=-14, work=-15;

struct Finish {
    int albedo, normal;
};

// The body and its graphics have one top coat. Only the body carries
// metallic pigment. For solid racing colours the unused normal slot selects
// the same polished coat as metallic paint (cube.frag).
constexpr Finish livery(int body,bool main_colour) {
    if (body==satin) return {satin,satin};
    return {main_colour ? body:solid,metallic};
}

// Scorch every material once, including trim. Restore both slots on repair:
// a plate, painted stripe or textured part can use different values.
struct Scorch {
    struct Original {
        glm::vec3 tint,fallback;
        int albedo,normal;
    };
    std::vector<Original> saved;

    template<class Parts>
    void apply(Parts& parts,size_t first,size_t count) {
        if (!saved.empty() || first>=parts.size()) return;
        count=std::min(count,parts.size()-first);
        saved.reserve(count);
        for (size_t i=0;i<count;++i) {
            auto& g=parts[first+i];
            saved.push_back({g.tint,g.fallback,g.tex_albedo,g.tex_normal});
            g.tint=g.tint*.10f+glm::vec3(.012f);
            g.fallback=g.fallback*.10f+glm::vec3(.012f);
            if (g.tex_albedo==solid || g.tex_albedo==metallic || g.tex_albedo==satin || g.tex_albedo==work)
                g.tex_albedo=g.tex_normal=-1;
        }
    }

    template<class Parts>
    void restore(Parts& parts,size_t first) {
        for (size_t i=0;i<saved.size() && first+i<parts.size();++i) {
            auto& g=parts[first+i];
            const auto& original=saved[i];
            g.tint=original.tint;
            g.fallback=original.fallback;
            g.tex_albedo=original.albedo;
            g.tex_normal=original.normal;
        }
        saved.clear();
    }
};

} // namespace vibe::car_paint
