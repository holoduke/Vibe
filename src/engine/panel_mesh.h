#pragma once

#include "engine/car_damage.h"
#include <glm/geometric.hpp>
#include <algorithm>
#include <glm/vec3.hpp>
#include <cstdint>
#include <unordered_map>
#include <vector>

namespace vibe::car_damage {

// Welded skins that can buckle independently of the detachable pieces.
// Classify in the rest frame, before a roll or side hit changes the outline.
enum class SkinPanel : uint8_t {
    Frame, Roof, LeftQuarter, RightQuarter, LeftSill, RightSill, LeftPillar, RightPillar,
    LeftRail, RightRail, LeftArch, RightArch, Nose, Tail
};

inline SkinPanel skin_panel(const Shape& s,glm::vec3 p) {
    const float axle=.5f*(s.wheel[2].z+s.wheel[3].z);
    const float front=.5f*(s.wheel[0].z+s.wheel[1].z);
    const float width=std::abs(p.x)/std::max(.3f,s.hull_x);
    const bool left=p.x<0;
    if (p.y>s.hi.y-.15f && width<.82f && p.z>front && p.z<axle+.28f) return SkinPanel::Roof;
    if (p.y>s.hi.y-.13f && p.z>front && p.z<axle+.28f) return left ? SkinPanel::LeftRail:SkinPanel::RightRail;
    if (p.z<front-s.wheel_r && p.y>.16f) return SkinPanel::Nose;
    if (p.z>axle+s.wheel_r && p.y>.16f) return SkinPanel::Tail;
    if (width<.62f) return SkinPanel::Frame;
    if (width>.78f && std::abs(p.z-axle)<.85f*s.wheel_r && p.y<2.6f*s.wheel_r)
        return left ? SkinPanel::LeftArch:SkinPanel::RightArch;
    if (p.y<.33f && p.z>front+s.wheel_r && p.z<axle-s.wheel_r)
        return left ? SkinPanel::LeftSill:SkinPanel::RightSill;
    if (p.y>s.seat.y-.08f && p.z>front && p.z<axle+.22f)
        return left ? SkinPanel::LeftPillar:SkinPanel::RightPillar;
    if (p.z>s.seat.z+.45f && p.y>.25f)
        return left ? SkinPanel::LeftQuarter:SkinPanel::RightQuarter;
    return SkinPanel::Frame;
}

// Keep the index buffer immutable during a race. Only duplicate a vertex
// where two stamped panels share it. The weld remains closed at rest.
template<class Vertex>
std::vector<uint8_t> split_skins(std::vector<Vertex>& vertices,std::vector<uint32_t>& indices,const Shape& shape) {
    std::vector<uint8_t> skins(vertices.size(),255);
    std::unordered_map<uint64_t,uint32_t> copies;
    for (size_t t=0;t+2<indices.size();t+=3) {
        const auto centre=(vertices[indices[t]].position+vertices[indices[t+1]].position+
                           vertices[indices[t+2]].position)/3.f;
        const auto panel=uint8_t(skin_panel(shape,centre));
        for (size_t k=t;k<t+3;++k) {
            const auto v=indices[k];
            if (skins[v]==255 || skins[v]==panel) { skins[v]=panel; continue; }
            auto [it,added]=copies.emplace((uint64_t(v)<<8)|panel,uint32_t(vertices.size()));
            if (added) {
                const auto copy=vertices[v];
                vertices.push_back(copy);
                skins.push_back(panel);
            }
            indices[k]=it->second;
        }
    }
    return skins;
}

// A pressed sheet yields around the footprint of the obstacle. A shallow
// hollow, a narrow return lip and two tapered ridges run along its stiff
// direction. Keep the highest load at overlaps so repeated hits cannot
// stack multiple layers of the same fold. The cage supplies the main crush.
inline glm::vec3 panel_relief(SkinPanel panel,int piece,glm::vec3 p,const std::vector<Mark>& marks,float& scratch) {
    const bool roof=panel==SkinPanel::Roof;
    const bool pillar=panel==SkinPanel::LeftPillar || panel==SkinPanel::RightPillar;
    const bool sill=panel==SkinPanel::LeftSill || panel==SkinPanel::RightSill;
    const bool lid=roof || piece==kBonnet || piece==kBoot;
    const bool bumper=piece==kBumperF || piece==kBumperR || panel==SkinPanel::Nose || panel==SkinPanel::Tail;
    const bool arch=panel==SkinPanel::LeftArch || panel==SkinPanel::RightArch;
    const bool rail=panel==SkinPanel::LeftRail || panel==SkinPanel::RightRail;
    const float compliance=pillar ? .32f:sill ? .51f:roof ? 1.12f:bumper ? .74f:arch ? 1.29f:rail ? .42f:1.f;
    float best=0;
    glm::vec3 delta(0);
    for (const auto& m:marks) {
        const float strain=std::max(m.dent,m.shortening);
        if (strain<.018f || m.r<.05f) continue;
        const auto r=p-m.p;
        const float radius=std::clamp(m.r*.74f,.16f,.66f);
        if (glm::dot(r,r)>radius*radius) continue;
        const float along=glm::dot(r,m.dir);
        const auto across=r-along*m.dir;
        const float x=lid || bumper ? across.x:across.z;
        const float y=lid ? across.z:across.y;
        const float skew=.24f*std::sin(float(m.seed)*1.41f);
        const float u=(x+skew*y)/radius, v=(y-skew*x)/radius;
        const float radial=std::sqrt(glm::dot(across,across)/(radius*radius)+.75f*v*v);
        const float strength=glm::smoothstep(.018f,.14f,strain)*
            (1.f-glm::smoothstep(.22f,.62f,std::abs(along)/radius))*
            (1.f-glm::smoothstep(.72f,1.f,radial));
        if (strength<=best) continue;
        best=strength;
        const float bowl=1.f-glm::smoothstep(.08f,.48f,radial);
        const float lip=1.f-glm::smoothstep(0.f,.18f,std::abs(radial-.53f));
        const float ridge=1.f-glm::smoothstep(.008f,.16f,std::abs(std::abs(v)-.31f+.22f*u*u));
        const float rake=ridge*glm::smoothstep(.15f,.44f,std::abs(u));
        delta=m.dir*(strength*compliance*(.019f*bowl-.010f*lip-.013f*rake));
        // A compressed span wrinkles perpendicular to the shortening.
        // The narrow raised folds steepen as more metal packs into it.
        const float packed=glm::smoothstep(.028f,.14f,m.shortening)*strength;
        if (packed>0 && !pillar) {
            const float across_fold=v+.20f*u*u+skew*.37f;
            const float phase=(across_fold+.11f)*17.f;
            const float accordion=std::cos(phase)-.28f*std::cos(2*phase);
            delta+=m.dir*(packed*compliance*.018f*accordion);
            scratch=std::max(scratch,packed*glm::smoothstep(.37f,.72f,accordion));
        }
        if (arch || rail) {
            const float peel=glm::smoothstep(.078f,.21f,strain)*strength;
            delta.x+=(p.x<0 ? -1.f:1.f)*peel*(arch ? .063f:.024f);
            delta.y+=peel*.018f;
            scratch=std::max(scratch,peel*.85f);
        }
        // Paint splits along the tensile ridge, leaving clear coat between folds.
        scratch=std::max(scratch,strength*(.54f*lip+.72f*rake));
    }
    return delta;
}

// Two leaves of a shortened bonnet meet in a transverse ridge. Keep both
// ends attached and let the struck side rise first in an offset collision.
inline glm::vec3 bonnet_fold(glm::vec3 p,glm::vec3 centre,glm::vec3 half,const std::vector<Mark>& marks) {
    if (half.z<.12f || half.x<.1f) return {};
    const float u=std::clamp((p.z-centre.z)/half.z,-1.f,1.f);
    float load=0,offset=0;
    for (const auto& m:marks) {
        if (m.dir.z<.45f || m.p.z>centre.z || m.p.z<centre.z-half.z-1.1f) continue;
        float crush=std::max(m.shortening,.65f*m.dent)*m.dir.z;
        float extent=1-glm::smoothstep(.15f,.4f+half.x+m.r,std::abs(m.p.x-p.x));
        if (crush*extent>load) { load=crush*extent; offset=std::clamp(m.p.x/half.x,-1.f,1.f); }
    }
    const float fold=glm::smoothstep(.045f,.20f,load);
    const float peak=offset*.16f*std::clamp((p.x-centre.x)/half.x,-1.f,1.f);
    const float tent=std::max(0.f,1-std::abs(u-peak)/(u<peak ? 1+peak:1-peak));
    return {0.f,fold*tent*std::min(.28f,.47f*half.z),fold*.065f*tent};
}

// Prepare an irregular fracture line along existing triangle edges.
// Coincident vertices stay closed until the two lips are displaced by
// local overload. No index buffer changes while the renderer is using it.
template<class Vertex>
std::vector<int8_t> panel_seam(std::vector<Vertex>& vertices,std::vector<uint32_t>& indices,
                               glm::vec3 centre,bool longitudinal) {
    std::vector<int8_t> lip(vertices.size());
    std::vector<uint32_t> other(vertices.size(),~0u);
    for (size_t t=0;t+2<indices.size();t+=3) {
        const auto p=(vertices[indices[t]].position+vertices[indices[t+1]].position+
                      vertices[indices[t+2]].position)/3.f-centre;
        const float side=longitudinal ? p.z+.08f*p.y:p.x+.12f*p.z;
        const int8_t sign=side<0 ? -1:1;
        for (size_t k=t;k<t+3;++k) {
            const auto v=indices[k];
            if (lip[v] && lip[v]!=sign) {
                if (other[v]==~0u) {
                    other[v]=uint32_t(vertices.size());
                    const Vertex duplicate=vertices[v];
                    vertices.push_back(duplicate);
                    lip.push_back(sign);
                }
                indices[k]=other[v];
            } else lip[v]=sign;
        }
    }
    return lip;
}


// Large flat panels can span a whole crush zone with just two triangles.
// Bisect long edges on the damage mesh only. The edge test uses both ends
// so adjacent triangles make the same split even across material seams.
template<class Vertex>
void refine_panels(std::vector<Vertex>& vertices, std::vector<uint32_t>& indices, float nose, float tail, bool painted=false) {
    const float spacing=painted ? (tail-nose>5.6f ? .125f:.072f):.16f;
    std::unordered_map<uint64_t,uint32_t> midpoints;
    std::vector<uint32_t> refined;
    refined.reserve(indices.size());
    auto split=[&](auto&& self,uint32_t a,uint32_t b,uint32_t c,int depth)->void {
        const uint32_t ids[]={a,b,c};
        int edge=-1;
        float longest=spacing*spacing;
        for (int k=0;k<3;++k) {
            const auto& p=vertices[ids[k]].position;
            const auto& q=vertices[ids[(k+1)%3]].position;
            // A long bus or truck may have just two triangles between
            // pillars. Give a side impact vertices to move below the windows.
            const bool lowerSide=tail-nose>5.6f && std::min(p.y,q.y)<1.9f &&
                ((p.x>0.75f && q.x>0.75f) || (p.x< -0.75f && q.x< -0.75f));
            if (!painted && !lowerSide && std::min(p.z,q.z)>nose+1.35f && std::max(p.z,q.z)<tail-1.35f) continue;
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
