#pragma once
#include "engine/car_lattice.h"

namespace vibe::car_lattice {

// Reconstruct each retained impression in the undeformed sheet's two
// tangent directions. The distance between stations varies along the
// body. A long van side needs a different reach than a bumper corner.
struct Fold {
    Site site;
    glm::vec3 across,along;
    float depth,forward,back;
    float weight(glm::vec3 p) const {
        const auto d=p-site.point;
        const float u=std::abs(glm::dot(d,across));
        if (u>=1.f) return 0;
        const float z=glm::dot(d,along);
        const float v=std::abs(z)*(z>0 ? forward:back);
        if (v>=1.f) return 0;
        const float offset=std::abs(glm::dot(d,site.inward));
        // Keep the fold on its own skin, clear of the opposite face.
        const float wall=1.f-glm::smoothstep(.10f,std::max(.22f,site.span),offset);
        return wall*(1.f-u*u*(3.f-2.f*u))*(1.f-v*v*(3.f-2.f*v));
    }
};

struct PanelField {
    std::array<Fold,Record{}.size()> folds;
    int n=0;
    PanelField(const std::vector<glm::vec3>& rest,const Record& dents) {
        if (rest.size()!=32) return;
        for (auto r:dents) if (r.mm && r.node<count) {
            const int id=r.node;
            auto& f=folds[n++];
            f.site=site(rest,id);
            f.depth=.001f*r.mm;
            const auto across=site(rest,id^1).point-f.site.point;
            f.across=across/std::max(.0025f,glm::dot(across,across));
            if (id>=128) {
                f.along={0,1,0};
                f.forward=f.back=1.f/std::max(.05f,std::abs(site(rest,id^4).point.y-f.site.point.y));
            } else {
                f.along={0,0,1};
                const int row=id/width;
                auto spacing=[&](int i) {
                    return 1.f/std::max(.05f,rest[4*i+4].z-rest[4*i].z);
                };
                f.forward=spacing(std::min(row,6));
                f.back=spacing(std::max(row-1,0));
            }
        }
    }
    glm::vec3 displacement(glm::vec3 p) const {
        glm::vec3 push(0);
        float weight=0;
        for (int i=0;i<n;++i) {
            const auto& f=folds[i];
            const float w=f.weight(p);
            push+=f.site.inward*(w*f.depth);
            weight+=w;
        }
        return push/std::max(1.f,weight);
    }
};

} // namespace vibe::car_lattice
