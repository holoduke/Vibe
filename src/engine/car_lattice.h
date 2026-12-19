#pragma once
#include "engine/car_structure.h"
#include "engine/car_impression.h"
#include <glm/glm.hpp>
#include <array>
#include <cstdint>
#include <vector>

namespace vibe::car_lattice {

// Eight rings around the four rails, plus a recessed grid at each end.
// Indices are material coordinates. They survive a folded or inverted face.

struct Site {
    glm::vec3 point, inward;
    float span;
};
inline Site site(const std::vector<glm::vec3>& rest,int id) {
    const bool cap=id>=128;
    const int row=cap ? (id>=144 ? 7:0):id/16;
    const int face=(id/4)%4;
    const float u=(.5f+float(id%4))*.25f;
    const auto* p=rest.data()+4*row;
    if (cap) {
        const float v=(.5f+float(face))*.25f;
        return {glm::mix(glm::mix(p[0],p[1],u),glm::mix(p[2],p[3],u),v),
                {0,0,row ? -1.f:1.f},std::max(.23f,.22f*glm::distance(p[0],p[1]))};
    }
    constexpr int ends[5]={0,2,3,1,0};
    const auto a=p[ends[face]],b=p[ends[face+1]];
    const auto axis=glm::vec3(b.y-a.y,a.x-b.x,0.f);
    return {glm::mix(a,b,u),axis/std::max(.01f,glm::length(axis)),
            std::clamp(.36f*glm::distance(a,b),.25f,.72f)};
}
// Material coordinates of a contact. Use the same weights to read
// deflection and distribute work, including where two faces meet.
struct Footprint {
    uint8_t id[12]{};
    float weight[12]{};
    int n=0;
    void row(int start,float u,float share) {
        if (share<=0) return;
        const float x=std::clamp(u*4.f-.5f,0.f,3.f);
        const int i=int(x);
        const float t=x-i;
        id[n]=uint8_t(start+i); weight[n++]=share*(1.f-t);
        if (t>0) { id[n]=uint8_t(start+i+1); weight[n++]=share*t; }
    }
};
inline Footprint footprint(const std::vector<glm::vec3>& rest,glm::vec3 p,glm::vec3 inward) {
    Footprint f;
    if (rest.size()<32) return f;
    auto axis=glm::abs(inward);
    // Let an oblique blow wrap around the corner. A small tangential
    // component must not put a dent on a distant end of the vehicle.
    axis=glm::max(axis-glm::vec3(.55f*std::max({axis.x,axis.y,axis.z})),glm::vec3(0));
    if (axis.z>0 && axis.x+axis.y>0) {
        // A diagonal door strike can reach the bumper only within
        // the end bay. Fade its share as the contact moves inboard.
        const int end=inward.z>0 ? 0:28;
        const float span=std::abs(rest[end].z-rest[end ? 24:4].z);
        axis.z*=1.f-glm::smoothstep(0.f,std::max(.01f,span),std::abs(p.z-rest[end].z));
    }
    const float sum=axis.x+axis.y+axis.z;
    if (!(sum>0)) return f;
    axis/=sum;
    auto uv=[&](int ring) {
        const auto* q=rest.data()+4*ring;
        const float v=std::clamp((p.y-q[0].y)/std::max(.01f,q[2].y-q[0].y),0.f,1.f);
        const float left=glm::mix(q[0].x,q[2].x,v),right=glm::mix(q[1].x,q[3].x,v);
        return glm::vec2((p.x-left)/std::max(.01f,right-left),v);
    };
    if (axis.z>0) {
        const bool front=inward.z>0;
        const auto st=uv(front ? 0:7);
        const float y=std::clamp(st.y*4.f-.5f,0.f,3.f);
        const int start=(front ? 128:144)+4*int(y);
        const float t=y-int(y);
        f.row(start,st.x,axis.z*(1-t));
        f.row(start+4,st.x,axis.z*t);
    }
    if (axis.x+axis.y>0) {
        int r=0;
        while (r<6 && rest[4*r+4].z<p.z) ++r;
        const float z0=rest[4*r].z;
        const float t=std::clamp((p.z-z0)/std::max(.01f,rest[4*r+4].z-z0),0.f,1.f);
        for (int j=0;j<2;++j) {
            const auto st=uv(r+j);
            const int base=16*(r+j);
            const float share=j ? t:1-t;
            f.row(base+(inward.x>0 ? 0:8),inward.x>0 ? st.y:1-st.y,axis.x*share);
            f.row(base+(inward.y<0 ? 4:12),inward.y<0 ? st.x:1-st.x,axis.y*share);
        }
    }
    return f;
}

// The cage owns the total mass. Resolve the relative motion of the
// stamped steel and its backing along each local normal. Internal
// motion cannot give the whole car linear or angular momentum.
struct Node {
    float x=0, speed=0, set=0, force=0, yield=0;
};
struct Joint {
    uint8_t a,b;
    float stiffness, limit, rest=0;
    bool torn=false;
};
class Lattice {
    std::vector<Node> nodes_;
    std::vector<Joint> joints_;
    float mass_=0, clock_=0, awake_=0;
    Record record_{};

    void retain(int id) {
        const int mm=int(std::round(nodes_[id].set*1000));
        if (mm<3) return;
        auto* slot=&record_[0];
        for (auto& r:record_) {
            if (r.mm && r.node==id) {slot=&r; break;}
            if (slot->mm>r.mm) slot=&r;
        }
        if (mm>slot->mm) {
            *slot={uint8_t(id),uint8_t(mm)};
        }
    }

public:
    bool seeded=false;
    void init(const std::vector<glm::vec3>& rest,float kg,const car_structure::Layout& layout) {
        *this={};
        if (rest.size()!=32) return;
        nodes_.resize(count);
        mass_=std::clamp(.075f*kg/count,.34f,2.1f);
        joints_.reserve(600);
        const float length=std::max(.1f,rest[28].z-rest[0].z);
        for (int i=0;i<count;++i) {
            const auto s=site(rest,i);
            const float z=(s.point.z-rest[0].z)/length;
            const bool cell=z>=layout.bulkhead && z<=layout.back;
            const bool sill=i<128 && (i%16==0 || i%16>=11);
            const float strength=(cell ? 1.f+layout.pillar_stop:1.f)*(sill ? 1.65f:1.f);
            nodes_[i].yield=(4900.f+18000.f*layout.rail_depth)*strength;
        }
        auto join=[&](int a,int b,float factor) {
            const auto d=glm::distance(site(rest,a).point,site(rest,b).point);
            joints_.push_back({uint8_t(a),uint8_t(b),factor*mass_*6800.f/std::max(.20f,d),
                               std::clamp(d*.14f,.017f,.065f)});
        };
        for (int r=0;r<rings;++r) for (int u=0;u<width;++u) {
            const int a=r*width+u,b=r*width+(u+1)%width;
            join(a,b,1.f);
            if (r==rings-1) continue;
            join(a,a+width,1.35f);
            join(a,b+width,.55f);
            join(b,a+width,.55f);
        }
        for (int end=0;end<2;++end) for (int y=0;y<4;++y) for (int x=0;x<4;++x) {
            const int a=128+end*16+y*4+x,b=end*112;
            join(a,x==3 ? b+11-y:a+1,1);
            join(a,y==3 ? b+4+x:a+4,1);
            if (!x) join(a,b+y,1);
            if (!y) join(a,b+15-x,1);
            if (x<3 && y<3) { join(a,a+5,.55f); join(a+1,a+4,.55f); }
        }
    }
    void restore(const Record& saved) {
        if (seeded || nodes_.empty() || !valid(saved)) return;
        seeded=true;
        record_=saved;
        for (auto r:saved) if (r.mm && r.node<count)
            nodes_[r.node].x=nodes_[r.node].set=.001f*r.mm;
        // Rebuild at rest. No stored spring energy on reactivation.
        for (auto& j:joints_) {
            j.rest=nodes_[j.b].x-nodes_[j.a].x;
            j.torn=std::abs(j.rest)>2.35f*j.limit;
        }
    }
    int size() const { return int(nodes_.size()); }
    int links() const { return int(joints_.size()+nodes_.size()); }
    int torn() const {
        return int(std::count_if(joints_.begin(),joints_.end(),[](const auto& j){return j.torn;}));
    }
    const Record& record() const { return record_; }
    float depth(int id) const { return nodes_.empty() ? 0.f:nodes_[id].x; }
    float depth(const Footprint& f) const {
        float x=0;
        for (int i=0;i<f.n;++i) x+=f.weight[i]*depth(f.id[i]);
        return x;
    }
    float energy() const {
        if (awake_<=0) return 0;
        float sum=0;
        for (const auto& n:nodes_) {
            const float d=n.x-n.set;
            sum+=mass_*(n.speed*n.speed+27000.f*d*d);
        }
        for (const auto& j:joints_) if (!j.torn) {
            const float d=nodes_[j.b].x-nodes_[j.a].x-j.rest;
            sum+=j.stiffness*d*d;
        }
        return sum*.5f;
    }
    void strike(int id,float work) {
        if (nodes_.empty() || work<.01f) return;
        seeded=true;
        auto& n=nodes_[id];
        // Plastic work goes into a progressively densifying support.
        // The small elastic remainder excites the connected panel.
        // Integrate F(x) = yield * (1 + 24 x) over the crush stroke.
        // Rationalise the root so small solver impulses still accumulate.
        const float w=.94f*work/n.yield;
        const float k=1.f+24.f*n.set;
        const float delta=2.f*w/(k+std::sqrt(k*k+48.f*w));
        const float step=std::min(.115f-n.set,delta);
        n.set+=step;
        n.speed=std::min(3.2f,std::sqrt(std::max(0.f,n.speed)*std::max(0.f,n.speed)+.12f*work/mass_));
        if (step>0) { n.x+=step; retain(id); }
        awake_=.20f;
    }
    void strike(const Footprint& f,float work) {
        for (int i=0;i<f.n;++i) strike(f.id[i],work*f.weight[i]);
    }
    void advance(float h) {
        if (awake_<=0) return;
        clock_+=h;
        if (clock_<.002f) return;
        // Integrate with bounded steps even after a stalled frame.
        while (clock_>.00001f && awake_>0) {
            const float dt=std::min(clock_,.00125f);
            clock_-=dt;
            awake_-=dt;
            for (auto& n:nodes_) n.force=mass_*27000.f*(n.set-n.x);
            for (auto& j:joints_) if (!j.torn) {
                auto& a=nodes_[j.a];
                auto& b=nodes_[j.b];
                const float delta=b.x-a.x;
                if (std::abs(delta)>2.35f*j.limit) {j.torn=true; continue;}
                const float elastic=std::clamp(delta-j.rest,-j.limit,j.limit);
                j.rest=delta-elastic;
                const float f=j.stiffness*elastic;
                a.force+=f; b.force-=f;
            }
            for (auto& n:nodes_) {
                n.speed=(n.speed+dt*n.force/mass_)/(1+dt*110.f);
                n.x=std::clamp(n.x+dt*n.speed,-.01f,.14f);
            }
        }
        if (awake_<=0) {
            for (auto& n:nodes_) {n.x=n.set; n.speed=0;}
            // Once the vibrations die away a new impact must not
            // release residual spring energy from the previous one.
            for (auto& j:joints_) j.rest=nodes_[j.b].set-nodes_[j.a].set;
            clock_=0;
        }
    }
};
}
