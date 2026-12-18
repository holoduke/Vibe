#pragma once
#include "engine/car_damage.h"
#include "engine/car_skin.h"
#include <algorithm>
#include <cmath>

namespace vibe::car_damage {

// A failed cradle is carried inboard by the relative movement of its
// two crossmembers. Use replicated deformation so a remote wreck has
// the same settled geometry. Leave the radiator and tower edges fixed.
inline glm::vec3 cradle_shift(const Cage& cage,bool rear,glm::vec3 p,glm::vec3 pivot,glm::vec3 half) {
    if (cage.rest.size()<16 || cage.pos.size()!=cage.rest.size()) return {};
    const auto q=glm::abs(p-pivot)/glm::max(half,glm::vec3(.01f));
    const float mask=(1-glm::smoothstep(.42f,.80f,q.x))*(1-glm::smoothstep(.64f,.95f,q.z));
    if (mask==0) return {};
    auto move=[&](size_t k){return cage.pos[k]-cage.rest[k];};
    auto centre=[&](size_t k){return .5f*(move(k)+move(k+1));};
    const size_t end=rear ? cage.rest.size()-4:0;
    const auto d=centre(end)-centre(rear ? end-8:8);
    const float sign=rear ? -1.f:1.f;
    float crush=d.z*sign;
    const float offset=std::clamp((move(end).z-move(end+1).z)*sign,-.36f,.36f);
    const float roll=std::clamp((p.x-pivot.x)/std::max(.05f,half.x),-1.f,1.f);
    return mask*glm::smoothstep(.09f,.47f,crush)*glm::vec3(
        std::clamp(.17f*d.x+.08f*offset,-.064f,.064f),-.034f+.05f*offset*roll,
        sign*std::clamp(.22f*crush-.16f*roll*offset,0.f,.135f));
}

// Secondary shell solved in the damage worker. Coordinates follow a
// continuous strip from left sill, over the roof, down to right sill.
// Welding the edges in this grid avoids cracks between adjacent panels.
struct Sheet {
    static constexpr int side=car_skin::side, top=car_skin::top, width=car_skin::width, subdivisions=car_skin::subdivisions;
    struct Point {
        glm::vec3 rest, support, x;
        float strain=0, scar=0;
        float axial=0, transverse=0;
        bool weld=false;
    };
    struct Link { int a,b; float length,stiffness; };
    std::vector<Point> point;
    std::vector<Link> links;
    int rows=0, torn=0;
    static glm::vec3 section(const std::vector<glm::vec3>& v,int i,int u) {
        if (u<=side) return glm::mix(v[i],v[i+2],float(u)/side);
        if (u<=side+top) return glm::mix(v[i+2],v[i+3],float(u-side)/top);
        return glm::mix(v[i+3],v[i+1],float(u-side-top)/side);
    }
    void solve(const Cage& cage) {
        point.clear(); links.clear(); rows=torn=0;
        if (!cage.valid() || cage.stations<2 || cage.rest.size()!=size_t(4*cage.stations)) return;
        rows=(cage.stations-1)*subdivisions+1;
        point.reserve(rows*width);
        links.reserve(rows*width*4);
        for (int j=0;j<rows;++j) for (int u=0;u<width;++u) {
            const int i=std::min(j/subdivisions,cage.stations-2);
            const float t=float(j-i*subdivisions)/subdivisions;
            auto at=[&](const auto& v) {return glm::mix(section(v,4*i,u),section(v,4*i+4,u),t);};
            const auto anchor=at(cage.pos);
            Point p{at(cage.rest),anchor,anchor};
            p.weld=j%subdivisions==0 && (u==0 || u==side || u==side+top || u==width-1);
            point.push_back(p);
        }
        auto connect=[&](int a,int b,float stiffness) {
            auto& p=point[a]; auto& q=point[b];
            const float l=glm::distance(p.rest,q.rest);
            if (l<.005f) return;
            const float k=glm::distance(p.support,q.support)/l-1;
            p.strain=std::max(p.strain,-k);
            q.strain=std::max(q.strain,-k);
            if (std::abs(a-b)==width) {
                p.axial=std::max(p.axial,-k); q.axial=std::max(q.axial,-k);
            } else if (std::abs(a-b)==1) {
                p.transverse=std::max(p.transverse,-k); q.transverse=std::max(q.transverse,-k);
            }
            if (k>.34f) { p.scar=q.scar=1; ++torn; return; }
            // Permanent shortening of crushed sheet, longer travel in folds.
            links.push_back({a,b,l*(1+std::clamp(k,-.7f,.28f)*.64f),stiffness});
        };
        for (int j=0;j<rows;++j) for (int u=0;u<width;++u) {
            const int a=j*width+u;
            if (u) connect(a,a-1,.55f);
            if (!j) continue;
            connect(a,a-width,.65f);
            if (u) { connect(a,a-width-1,.20f); connect(a-1,a-width,.20f); }
        }
        for (int j=0;j<rows;++j) for (int u=1;u<width-1;++u) {
            auto& p=point[j*width+u];
            if (p.weld) continue;
            // Small imperfections select the direction of local buckling.
            const float fold=glm::smoothstep(.06f,.45f,p.strain);
            const auto n=u<side ? glm::vec3(-1,0,0):u>side+top ? glm::vec3(1,0,0):glm::vec3(0,1,0);
            // The strongest compression selects the fold direction.
            // A collapsing pillar kinks across the roof edge while a
            // shortening rail pleats the bonnet across its width.
            const float across=glm::smoothstep(-.13f,.13f,p.transverse-p.axial);
            const float skew=.54f*std::sin(.75f*j+.67f*u);
            const float wave=glm::mix(std::sin(2.27f*j+.37f*u+skew),
                                      std::sin(2.38f*u+.26f*j-skew),across);
            p.x+=n*(fold*.052f*wave);
        }
        for (int pass=0;pass<8;++pass) {
            for (size_t i=0;i<links.size();++i) {
                const auto& l=links[pass%2 ? links.size()-1-i:i];
                auto& a=point[l.a]; auto& b=point[l.b];
                const auto d=b.x-a.x;
                const float length=glm::length(d);
                if (length<.0001f) continue;
                const auto force=d*((length-l.length)*l.stiffness/length*(a.weld||b.weld ? 1.f:.5f));
                if (!a.weld) a.x+=force;
                if (!b.weld) b.x-=force;
            }
            for (auto& p:point) {
                const auto d=p.x-p.support;
                const float length=glm::length(d);
                p.x=p.support+d*std::min(.89f,.065f/std::max(.0001f,length));
                p.scar=std::max(p.scar,glm::smoothstep(.19f,.52f,p.strain)*glm::smoothstep(.009f,.05f,length));
            }
        }
    }

    void apply(const State& st,glm::vec3 rest,bool inner,glm::vec3& vertex,float& scratch) const {
        if (point.empty()) return;
        const auto strain=sample(st.cage,rest);
        vertex=car_deform::keep_out(st.cell,rest,vertex+glm::vec3(strain)*(inner?.38f:1.f));
        if (!inner) scratch=std::max(scratch,.97f*strain.w);
    }
    // Sample by position, never by triangle normal. Coincident edges
    // must receive the same displacement on both sides of a hard seam.
    glm::vec4 sample(const Cage& c,glm::vec3 pos) const {
        if (rows<2) return glm::vec4(0);
        int i=0;
        while (i+2<c.stations && pos.z>c.rest[4*i+4].z) ++i;
        const int base=4*i;
        const float t=std::clamp((pos.z-c.rest[base].z)/std::max(.01f,c.rest[base+4].z-c.rest[base].z),0.f,1.f);
        auto at=[&](int k){return glm::mix(c.rest[base+k],c.rest[base+k+4],t);};
        const auto bl=at(0),br=at(1),tl=at(2),tr=at(3);
        const float h=std::clamp((pos.y-bl.y)/std::max(.06f,tl.y-bl.y),0.f,1.f);
        const float x=std::clamp((pos.x-glm::mix(bl.x,tl.x,h))/std::max(.05f,glm::mix(br.x-bl.x,tr.x-tl.x,h)),0.f,1.f);
        const float z=(float(i)+t)*subdivisions;
        const int j=std::min(int(z),rows-2);
        auto strip=[&](float u) {
            const int k=std::clamp(int(u),0,width-2);
            auto value=[&](int a) {const auto& p=point[a]; return glm::vec4(p.x-p.support,p.scar);};
            auto row=[&](int r){return glm::mix(value(r*width+k),value(r*width+k+1),u-k);};
            return glm::mix(row(j),row(j+1),z-j);
        };
        const float outer=std::abs(2*x-1);
        const auto roof=strip(side+x*top);
        const auto wall=strip(x<.5f ? side*h:width-1-side*h);
        const float lateral=glm::smoothstep(.48f,.94f,outer);
        return glm::mix(roof,wall,lateral)*(std::max(lateral,glm::smoothstep(.38f,.9f,h)));
    }
};
}
