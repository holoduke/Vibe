#pragma once

#include <glm/geometric.hpp>
#include <algorithm>
#include <cstdint>
#include <unordered_map>
#include <vector>

namespace vibe::car_damage {

// Large flat panels can span a whole crush zone with just two triangles.
// Bisect long edges on the damage mesh only. The edge test uses both ends
// so adjacent triangles make the same split even across material seams.
template<class Vertex>
void refine_panels(std::vector<Vertex>& vertices, std::vector<uint32_t>& indices, float nose, float tail) {
    std::unordered_map<uint64_t,uint32_t> midpoints;
    std::vector<uint32_t> refined;
    refined.reserve(indices.size());
    auto split=[&](auto&& self,uint32_t a,uint32_t b,uint32_t c,int depth)->void {
        const uint32_t ids[]={a,b,c};
        int edge=-1;
        float longest=0.16f*0.16f;
        for (int k=0;k<3;++k) {
            const auto& p=vertices[ids[k]].position;
            const auto& q=vertices[ids[(k+1)%3]].position;
            // A long bus or truck may have just two triangles between
            // pillars. Give a side impact vertices to move below the windows.
            const bool lowerSide=tail-nose>5.6f && std::min(p.y,q.y)<1.9f &&
                ((p.x>0.75f && q.x>0.75f) || (p.x< -0.75f && q.x< -0.75f));
            if (!lowerSide && std::min(p.z,q.z)>nose+1.35f && std::max(p.z,q.z)<tail-1.35f) continue;
            const float length2=glm::dot(p-q,p-q);
            if (length2>longest) { longest=length2; edge=k; }
        }
        if (edge<0 || depth>=12) {
            refined.insert(refined.end(),{a,b,c});
            return;
        }
        a=ids[edge]; b=ids[(edge+1)%3]; c=ids[(edge+2)%3];
        const uint64_t key=uint64_t(std::min(a,b))<<32 | std::max(a,b);
        auto [it,added]=midpoints.emplace(key,uint32_t(vertices.size()));
        const auto m=it->second;
        if (added) {
            Vertex v=vertices[a];
            v.position=(v.position+vertices[b].position)*0.5f;
            v.uv=(v.uv+vertices[b].uv)*0.5f;
            const auto normal=v.normal+vertices[b].normal;
            if (glm::dot(normal,normal)>1e-8f) v.normal=glm::normalize(normal);
            vertices.push_back(v);
        }
        self(self,a,m,c,depth+1);
        self(self,m,b,c,depth+1);
    };
    for (size_t i=0;i+2<indices.size();i+=3) split(split,indices[i],indices[i+1],indices[i+2],0);
    indices.swap(refined);
}

} // namespace vibe::car_damage
