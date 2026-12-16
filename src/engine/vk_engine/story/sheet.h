#pragma once
#include "game/level.h"
#include <algorithm>
#include <cmath>

namespace vibe::game::story {
// Position-based cloth. Gravity settles the sheet once at scene setup.
// The lateral hems then use the mesh wind channel, with contact areas pinned.
inline void drape_sheet(LevelMesh& m) {
    constexpr int W=49, H=85;
    constexpr float dx=.034f, dz=.032f;
    struct Volume { float x,z,rx,rz,h; };
    constexpr Volume body[] = {
        {0,-.74f,.195f,.235f,.30f}, {0,-.51f,.32f,.21f,.31f},
        {0,-.29f,.25f,.36f,.345f}, {0,.015f,.24f,.27f,.32f},
        {-.268f,-.21f,.112f,.44f,.24f},{.268f,-.215f,.112f,.44f,.24f},
        {-.116f,.37f,.155f,.45f,.246f},{.116f,.38f,.154f,.45f,.253f},
        {-.11f,.82f,.164f,.225f,.26f},{.11f,.82f,.164f,.225f,.255f}
    };
    m.verts.resize(W*H);
    auto point = [&](int i,int j)->glm::vec3& { return m.verts[j*W+i].p; };
    std::vector<glm::vec3> prev(W*H);
    for (int j=0;j<H;++j) for(int i=0;i<W;++i) {
        const float x=(i-W/2)*dx, z=(j-H/2)*dz;
        prev[j*W+i]=point(i,j)={x*.92f,.415f+.022f*std::sin(x*42+z*13)*std::cos(z*24-x*4),z*.94f};
    }
    auto link=[](glm::vec3& a,glm::vec3& b,float len,float strength){
        const glm::vec3 v=b-a;
        const float d=glm::length(v);
        if(d<1e-6f) return;
        const glm::vec3 corr=v*(.5f*strength*(1.f-len/d));
        a+=corr; b-=corr;
    };
    const float diag=std::sqrt(dx*dx+dz*dz);
    for(int tick=0;tick<58;++tick) {
        for(int k=0;k<W*H;++k) {
            glm::vec3& p=m.verts[k].p;
            const auto v=(p-prev[k])*.86f;
            prev[k]=p; p+=v; p.y-=.0038f;
        }
        for(int it=0;it<3;++it) for(int j=0;j<H;++j) for(int i=0;i<W;++i) {
            auto& p=point(i,j);
            if(i) link(p,point(i-1,j),dx,.93f);
            if(j) link(p,point(i,j-1),dz,.93f);
            if(i && j) link(p,point(i-1,j-1),diag,.5f);
            if(i+1<W && j) link(p,point(i+1,j-1),diag,.5f);
            if(i>1) link(p,point(i-2,j),2*dx,.22f);
            if(j>1) link(p,point(i,j-2),2*dz,.22f);
            float floor=.012f;
            for(const auto& b:body) {
                const float x=(p.x-b.x)/b.rx,z=(p.z-b.z)/b.rz;
                const float q=1-x*x-z*z;
                if(q>0) floor=std::max(floor,.065f+b.h*std::sqrt(q));
            }
            p.y=std::max(p.y,floor);
        }
    }
    for(auto& v : m.verts) {
        // A little slack gathers into creases as the fabric reaches the ground.
        const float slack=glm::smoothstep(.16f,.42f,std::abs(v.p.x));
        v.p.y+=slack*(.014f+.013f*std::sin(v.p.z*44.f+v.p.x*16.f+std::sin(v.p.z*17.f)));
        v.u=.21f*glm::smoothstep(.39f,.68f,std::abs(v.p.x));
        v.v=31.415926f+6.f*v.p.z+2.f*v.p.x;
    }
    for(int j=0;j<H;++j) for(int i=0;i<W;++i) {
        auto& v=m.verts[j*W+i];
        const auto across=point(std::min(i+1,W-1),j)-point(std::max(i-1,0),j);
        const auto along=point(i,std::min(j+1,H-1))-point(i,std::max(j-1,0));
        const auto n=glm::cross(along,across);
        v.n=glm::dot(n,n)>1e-14f ? glm::normalize(n) : glm::vec3(0,1,0);
        if(i+1<W && j+1<H){
            const uint32_t a=j*W+i;
            m.idx.insert(m.idx.end(),{a,a+W,a+1,a+1,a+W,a+W+1});
        }
    }
    m.bmin=glm::vec3(-.9f,-.04f,-1.3f);
    m.bmax=glm::vec3(.9f,.55f,1.3f);
}
}
