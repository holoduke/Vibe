#pragma once

#include "engine/prop_break.h"
#include "engine/physics_types.h"
#include "game/level.h"

namespace vibe::prop_break {
// Coordinates are in the original prop's frame. Only broad timber
// pieces split. Narrow stakes still snap at the foot as a single piece.
struct Fracture {
    float cut=0.f;                // fraction of width in the left piece
    float dent=0.f;
    glm::vec2 push{};
};

inline PhysStaticBox timber_box(glm::vec3 c,glm::vec3 h,float cut,bool right) {
    const float fraction=right ? 1.f-cut:cut;
    c.x+=h.x*(right ? cut:cut-1.f);
    h.x*=fraction;
    return {c,h};
}

inline Fracture fracture(Kind k,glm::vec3 half,glm::vec2 velocity,float offset) {
    Fracture f;
    const float speed=glm::length(velocity);
    if (speed<3.f) return f;
    f.push=velocity/speed;
    const bool wood=k==Kind::Pickets || k==Kind::FencePanel || k==Kind::Crate ||
                    k==Kind::Pallet || k==Kind::Hoarding || k==Kind::CornerBoard;
    if (wood && half.x>.20f && speed>=(k==Kind::Pickets ? 6.f:10.f)) {
        f.cut=std::clamp(.5f+.5f*offset/half.x,.27f,.73f);
    } else if (k==Kind::Barrel || k==Kind::StopBin || k==Kind::Cone) {
        f.dent=glm::smoothstep(3.f,20.f,speed);
    }
    return f;
}

// Keep the base of a cone planted while its flexible top folds. On a
// drum the near wall caves in and the rim buckles over the crease.
inline glm::vec3 crush_prop(glm::vec3 p,Kind k,const Fracture& f,glm::vec3 c,glm::vec3 half) {
    const auto d=p-c;
    const float h=glm::clamp(.5f+.5f*d.y/std::max(.01f,half.y),0.f,1.f);
    const glm::vec3 normal(f.push.x,0.f,f.push.y);
    if (k==Kind::Cone) {
        const float bend=f.dent*glm::smoothstep(.10f,.96f,h);
        return p+normal*(bend*half.y*1.35f)-glm::vec3(0,bend*h*half.y*.80f,0);
    }
    const float radius=std::max(.01f,std::min(half.x,half.z));
    const float face=glm::smoothstep(-.25f,1.f,-glm::dot(d,normal)/radius);
    const float crease=1.f-glm::smoothstep(0.f,.44f,std::abs(h-.53f));
    const float crush=f.dent*face;
    return p+normal*(radius*crush*(.16f+.64f*crease))-
             glm::vec3(0,half.y*crush*h*.39f,0);
}

template<class Bend>
inline void bend_mesh(game::LevelMesh& m,const Bend& bend) {
    m.bmin=glm::vec3(1e9f); m.bmax=-m.bmin;
    for (auto& v:m.verts) {
        const auto p=bend(v.p);
        // Transform the original tangent plane with the crease so
        // specular highlights follow the deformed surface.
        const auto u=glm::cross(v.n,std::abs(v.n.y)<.8f ? glm::vec3(0,1,0):glm::vec3(1,0,0));
        const auto t=glm::cross(v.n,u);
        const auto n=glm::cross(bend(v.p+.003f*u)-p,bend(v.p+.003f*t)-p);
        if (glm::dot(n,n)>1e-16f) v.n=glm::normalize(n);
        v.p=p;
        m.bmin=glm::min(m.bmin,p); m.bmax=glm::max(m.bmax,p);
    }
}

// Clip the actual painted triangles at the break, preserving winding,
// normals and texture coordinates on each independently moving piece.
inline game::LevelMesh broken_half(const game::LevelMesh& src,float cut,bool right) {
    game::LevelMesh dst=src;
    dst.idx.clear(); dst.verts.clear();
    dst.bmin=glm::vec3(1e9f); dst.bmax=-dst.bmin;
    auto distance=[&](glm::vec3 p){return (p.x-cut)*(right ? 1.f:-1.f);};
    for (size_t i=0;i+2<src.idx.size();i+=3) {
        game::LevelVertex poly[4];
        int n=0;
        auto a=src.verts[src.idx[i+2]];
        float da=distance(a.p);
        for (size_t j=0;j<3;++j) {
            const auto& b=src.verts[src.idx[i+j]];
            const float db=distance(b.p);
            if ((da<0 && db>0) || (da>0 && db<0)) {
                const float u=da/(da-db);
                const auto normal=glm::mix(a.n,b.n,u);
                poly[n++]={glm::mix(a.p,b.p,u),glm::dot(normal,normal)>1e-8f ? glm::normalize(normal):a.n,
                           glm::mix(a.u,b.u,u),glm::mix(a.v,b.v,u)};
            }
            if (db>=0) poly[n++]=b;
            a=b; da=db;
        }
        if (n<3) continue;
        const auto first=uint32_t(dst.verts.size());
        for (int j=0;j<n;++j) {
            dst.verts.push_back(poly[j]);
            dst.bmin=glm::min(dst.bmin,poly[j].p);
            dst.bmax=glm::max(dst.bmax,poly[j].p);
        }
        dst.idx.insert(dst.idx.end(),{first,first+1,first+2});
        if (n==4) dst.idx.insert(dst.idx.end(),{first,first+2,first+3});
    }
    return dst;
}
} // namespace vibe::prop_break
