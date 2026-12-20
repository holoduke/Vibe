#pragma once

#include "game/level.h"

#include <algorithm>
#include <array>
#include <vector>

namespace vibe::track_awning {

constexpr int roof=4;
struct Part {
    glm::vec3 origin{};
    std::vector<game::LevelMesh> meshes;
};
using Kit=std::array<Part,5>;

// The kit has one metal mesh for all four poles. Separate the corners
// without changing the UVs or merging the valance and canvas materials.
inline Kit separate(const std::vector<game::LevelMesh>& source) {
    Kit kit;
    for (const auto& m:source) {
        const bool poles=std::any_of(m.verts.begin(),m.verts.end(),[](const auto& v){return v.p.y<1.f;});
        if (!poles) { kit[roof].meshes.push_back(m); continue; }
        for (int k=0;k<4;++k) {
            auto leg=m;
            leg.idx.clear();
            leg.verts.clear();
            for (size_t j=0;j+2<m.idx.size();j+=3) {
                const auto p=m.verts[m.idx[j]].p;
                if ((int(p.x>0)+2*int(p.z>0))!=k) continue;
                for (int v=0;v<3;++v) {
                    leg.idx.push_back(uint32_t(leg.verts.size()));
                    leg.verts.push_back(m.verts[m.idx[j+v]]);
                }
            }
            if (!leg.idx.empty()) kit[k].meshes.push_back(std::move(leg));
        }
    }
    for (auto& part:kit) {
        glm::vec3 lo(1e9f),hi(-1e9f);
        for (const auto& m:part.meshes) for (const auto& v:m.verts) {
            lo=glm::min(lo,v.p); hi=glm::max(hi,v.p);
        }
        part.origin=.5f*(lo+hi);
        part.origin.y=std::max(0.f,lo.y);
        for (auto& m:part.meshes) {
            m.bmin=glm::vec3(1e9f); m.bmax=-m.bmin;
            for (auto& v:m.verts) {
                v.p-=part.origin;
                m.bmin=glm::min(m.bmin,v.p); m.bmax=glm::max(m.bmax,v.p);
            }
        }
    }
    return kit;
}

// Three legs can still support the canopy. A fast strike pulls the
// braces out with the leg. The canvas also drops on losing a second leg.
inline bool collapses(int lost,float speed) { return lost>=2 || (lost==1 && speed>=12.f); }

// The aluminium ridge folds toward one eave as the scissor frame
// closes. Opposite corners twist up, leaving the valance visible.
inline glm::vec3 fold(glm::vec3 p) {
    const float ridge=glm::smoothstep(.26f,1.18f,p.y);
    const float twist=p.x*p.z/6.f;
    return {p.x*(.89f+.04f*p.z),.14f+p.y*.34f+.12f*twist,
            p.z*.75f+ridge*(.54f+.12f*p.x)};
}

} // namespace vibe::track_awning
