#pragma once
#include <glm/glm.hpp>
#include <algorithm>
#include <cmath>
#include <vector>

namespace vibe::car_skin {

// Coordinates shared with the mesh worker. Two end grids cover the
// bumper faces. The underfloor still contacts through the rails.
constexpr int side=5, top=8, width=2*side+top+1, subdivisions=4;
constexpr int endSize=(top+1)*(side+1);

struct Patch {
    int index[4]{};
    glm::vec4 weight{0};
    float travel=0;
};

// Map a ray hit by its barycentric coordinates on the original quad.
// The indices survive folding, rotation and inversion of the triangle.
inline Patch locate(const size_t* ids,glm::vec3 w,int stations) {
    if (stations<2) return {};
    const int first=int(ids[0]/4);
    const bool cap=ids[1]/4==ids[0]/4 && ids[2]/4==ids[0]/4;
    const size_t common=ids[0]&ids[1]&ids[2];
    const size_t any=ids[0]|ids[1]|ids[2];
    if (!cap && !(any&2)) return {};
    const int rows=(stations-1)*subdivisions+1;
    const int stride=cap ? top+1:width;
    const int base=cap ? rows*width+(first ? endSize:0):0;
    float x=0,y=0;
    for (int k=0;k<3;++k) {
        const int corner=int(ids[k]%4);
        const float u=float(corner&1),v=float(corner>>1);
        const float across=cap ? u*top:(common&2) ? side+u*top:
                           (common&1) ? width-1-v*side:v*side;
        x+=w[k]*across;
        y+=w[k]*(cap ? v*side:float(ids[k]/4)*subdivisions);
    }
    const int last=cap ? side:rows-1;
    x=std::clamp(x,0.f,float(stride-1));
    y=std::clamp(y,0.f,float(last));
    const int a=std::min(int(x),stride-2),b=std::min(int(y),last-1);
    const int i=base+b*stride+a;
    const float s=x-a,t=y-b;
    // The thin skin spans stiffer welds at the four frame corners.
    const float seam=cap ? std::min(x,top-x):std::min(std::min(x,width-1-x),
        std::min(std::abs(x-side),std::abs(x-side-top)));
    const float rail=cap ? std::min(y,side-y):std::abs(y-subdivisions*std::round(y/subdivisions));
    const float travel=(cap?.009f:.018f)*glm::smoothstep(.05f,1.3f,std::max(seam,rail));
    return {{i,i+1,i+stride,i+stride+1},{(1-s)*(1-t),s*(1-t),(1-s)*t,s*t},travel};
}

struct Dent {glm::vec3 point,inward; float depth;};

// Bounded handoff to the render thread. Retain the deepest sample of
// each local depression rather than sending every solver iteration.
inline void record(std::vector<Dent>& list,Dent d) {
    if (d.depth<.001f) return;
    for (auto& old:list) if (glm::distance(old.point,d.point)<.24f && glm::dot(old.inward,d.inward)>.5f) {
        if (d.depth>old.depth) old=d;
        return;
    }
    if (list.size()<6) { list.push_back(d); return; }
    auto it=std::min_element(list.begin(),list.end(),[](auto& a,auto& b){return a.depth<b.depth;});
    if (d.depth>it->depth) *it=d;
}

struct Skin {
    // Each lump in the parent cage denotes the centre of mass of
    // sheet and backing together. Integrate their relative normal motion
    // with reduced mass. Equal and opposite motion leaves the total
    // momentum unchanged, without putting extra mass into the vehicle.
    struct Mode {
        float offset=0, speed=0;
        bool active=false;
    };
    static constexpr float fraction=.04f, omega=168.f, damping=38.f;
    float reduced=0;
    std::vector<Mode> modes;
    std::vector<int> active;

    float energy() const {
        float sum=0;
        for (int i:active) {
            const auto& m=modes[i];
            sum+=m.speed*m.speed+omega*omega*m.offset*m.offset;
        }
        return .5f*reduced*sum;
    }
    void excite(const Patch& p,float mass,float work) {
        if (p.travel<=0 || work<.00001f || depth.empty()) return;
        if (modes.empty()) {
            modes.resize(depth.size());
            reduced=mass/float(depth.size())*fraction*(1-fraction);
        }
        for (int k=0;k<4;++k) {
            const float share=work*p.weight[k];
            if (share<.00001f) continue;
            const int i=p.index[k];
            auto& m=modes[i];
            // Add no more kinetic energy than the allotted loss. A
            // returning patch first has to lose its outwards velocity.
            const float delta=std::sqrt(2*share/reduced);
            m.speed=std::min(1.2f,m.speed<0 ? m.speed+delta:
                             std::sqrt(m.speed*m.speed+delta*delta));
            if (!m.active) {active.push_back(i);m.active=true;}
        }
    }
    float clock=0;
    void advance(float dt) {
        if (active.empty()) return;
        clock+=dt;
        if (clock<1.f/600.f) return;
        const float h=clock;
        clock=0;
        const float inv=1.f/(1.f+h*(damping+h*omega*omega));
        const int boundary=int(modes.size())-2*endSize;
        const float transfer=std::min(.2f,14.f*h);
        const size_t count=active.size();
        // Damped motion through seams. Each exchange contracts the
        // speed difference and preserves the pair's combined momentum.
        auto link=[&](Mode& m,int j) {
            auto& b=modes[j];
            const float dv=(m.speed-b.speed)*transfer;
            if (!b.active) {
                if (std::abs(dv)<.003f) return;
                active.push_back(j);
                b.active=true;
            }
            b.speed+=dv;
            m.speed-=dv;
        };
        for (size_t n=0;n<count;++n) {
            const int i=active[n];
            auto& m=modes[i];
            const int stride=i<boundary ? width:top+1;
            const int first=i<boundary ? 0:boundary+(i-boundary)/endSize*endSize;
            const int last=i<boundary ? boundary:first+endSize;
            const int col=(i-first)%stride;
            if (col+1<stride) link(m,i+1);
            if (i+stride<last) link(m,i+stride);
            if (col && !modes[i-1].active) link(m,i-1);
            if (i-stride>=first && !modes[i-stride].active) link(m,i-stride);
        }
        size_t keep=0;
        for (int i:active) {
            auto& m=modes[i];
            m.speed=(m.speed-h*omega*omega*m.offset)*inv;
            m.offset+=h*m.speed;
            if (std::abs(m.speed)<.005f && std::abs(m.offset)<.00004f) m={};
            else active[keep++]=i;
        }
        active.resize(keep);
    }
    float flex(const Patch& p) const {
        if (active.empty() || !p.travel) return 0;
        float z=0;
        for (int k=0;k<4;++k) z+=p.weight[k]*modes[p.index[k]].offset;
        return std::clamp(z*(1-fraction),-.003f,.006f);
    }
    std::vector<float> depth;
    std::vector<Dent> fresh;
    float sample(const Patch& p) const {
        if (p.travel<=0 || depth.empty()) return 0;
        float value=0;
        for (int k=0;k<4;++k) value+=p.weight[k]*depth[p.index[k]];
        return std::min(value,p.travel);
    }
    float compress(const Patch& p,int stations,float joules) {
        if (p.travel<=0 || joules<=0) return 0;
        if (depth.empty()) depth.resize(((stations-1)*subdivisions+1)*width+2*endSize);
        const float old=sample(p);
        if (old>=p.travel) return 0;
        // A 12 kN local yield force rises as the sheet packs against
        // the frame. Partition work between the four neighbours.
        for (int k=0;k<4;++k) {
            float& d=depth[p.index[k]];
            const float yield=12000.f*(1.f+2.f*d/p.travel);
            d+=std::clamp(joules*p.weight[k]/yield,0.f,std::max(0.f,p.travel-d));
        }
        const float now=sample(p);
        return now>old ? now:0;
    }
};
}
