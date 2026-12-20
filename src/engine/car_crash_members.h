#pragma once
#include "engine/car_structure.h"

namespace car_structure {
// Three adjacent points on a continuous rail. The distance between
// the unit tangents is 2 sin(turn/2), independent of rigid motion and
// axial shortening. A factory bend in the roof starts stress free.
struct RailBend {
    float original=0, lever=0, strength=1;
    static float turn(glm::vec3 a,glm::vec3 b,glm::vec3 c) {
        const auto ab=b-a,bc=c-b;
        const float u=glm::length(ab),v=glm::length(bc);
        if (std::min(u,v)<.01f) return 0;
        return glm::length(bc/v-ab/u);
    }
    void init(glm::vec3 a,glm::vec3 b,glm::vec3 c,float gauge) {
        original=turn(a,b,c);
        lever=std::min(glm::distance(a,b),glm::distance(b,c));
        strength=gauge;
    }
    float damage(float angle) const {
        const float u=std::clamp((std::abs(angle-original)/strength-.07f)/.38f,0.f,1.f);
        return u*u*(3.f-2.f*u);
    }
    // Plastic bending moment. Project only the additional rotation
    // under load. A dent already present at the start of this step
    // cannot spring open, even on the first step of a restored car.
    float solve(const glm::vec3* old,glm::vec3* x,const float* inv,float alpha) const {
        const auto ab=x[0]-x[-4],bc=x[4]-x[0];
        const float u=glm::length(ab),v=glm::length(bc);
        if (lever<.02f || std::min(u,v)<.01f) return 0;
        const auto left=ab/u,right=bc/v;
        const auto change=right-left;
        const float angle=glm::length(change);
        const float excess=angle-original;
        if (std::abs(excess)<.012f) return 0;
        const float fold=damage(angle);
        if (angle<1e-5f) return fold;
        const float delta=angle-turn(old[-4],old[0],old[4]);
        if (delta*excess<=0) return fold;
        // Gradients of the turn at all three points. Their sum and
        // their net moment vanish, including on an asymmetric chassis.
        const auto dir=change/angle;
        const auto a=(dir-left*glm::dot(dir,left))/u;
        const auto c=(dir-right*glm::dot(dir,right))/v;
        const auto b=-a-c;
        const float weight=inv[-4]*glm::dot(a,a)+inv[0]*glm::dot(b,b)+inv[4]*glm::dot(c,c);
        const float support=strength*(1.f-.72f*fold);
        const float limit=.006f*support;
        const float lambda=std::clamp(delta,-limit,limit)/
            std::max(1e-6f,weight+alpha*10.f/(support*lever*lever));
        x[-4]-=a*(lambda*inv[-4]);
        x[0]-=b*(lambda*inv[0]);
        x[4]-=c*(lambda*inv[4]);
        return fold;
    }
};

// Load paths between existing shell nodes, so replication keeps the same
// station coordinates. Buckled stays shorten permanently. A torn stay
// stops carrying tension, leaving the independent cabin stops in place.
struct Stay {
    enum Type { Pillar, Subframe, Pickup, Firewall, Tunnel, Roof, Door, Tower };
    size_t a,b;
    Type kind;
    float original,rest;
    bool torn=false;
    float gauge=1;
    void yield(float length) {
        const float extension=(kind==Pickup || kind==Tower ? .145f:kind==Door ? .11f:
                               kind==Subframe ? .19f:.24f)*std::sqrt(gauge);
        if (length>rest+extension*original) torn=true;
        const float stroke=kind==Pillar ? .08f:kind==Roof ? .06f:kind==Door ? .026f:.045f;
        rest=std::min(rest,std::max(original*.23f,length+original*stroke));
    }
    void solve(glm::vec3 before,glm::vec3& x,glm::vec3& y,float ia,float ib,float alpha) const {
        if (torn) return;
        const auto axis=y-x;
        const float sq=glm::dot(axis,axis);
        if (sq<1.e-9f) return;
        // The extra webs engage as the outer skin folds onto them.
        // Keep ordinary chassis flex on the original beam network.
        if (kind>=Firewall && std::abs(sq-rest*rest)<.023f*rest*rest) return;
        const float length=std::sqrt(sq);
        const float old=glm::length(before);
        const float delta=length>rest ? length-std::max(rest,old):length-std::min(rest,old);
        if (delta*(length-rest)<=0) return;
        const float compliance=kind==Pillar ? 5.f:kind==Door ? 13.f:kind==Firewall ? 4.f:9.f;
        const auto impulse=axis*(delta/length/(ia+ib+alpha*compliance/gauge));
        x+=ia*impulse;
        y-=ib*impulse;
    }
};
inline std::vector<Stay> reinforcements(const Layout& body,const std::vector<glm::vec3>& points,size_t n) {
    std::vector<Stay> out;
    if (n<20 || n>points.size() || n%4) return out;
    auto add=[&](size_t a,size_t b,Stay::Type kind,float gauge=1.f) {
        const float span=glm::distance(points[a],points[b]);
        if (span>.02f && gauge>0) out.push_back({a,b,kind,span,span,false,gauge});
    };
    const size_t last=n/4-1;
    for (size_t side=0;side<2;++side) {
        for (size_t end:{size_t(0),last}) {
            const size_t hub=end ? last-1:1, next=end ? last-2:2;
            add(4*end+side,4*next+1-side,Stay::Subframe);
            add(4*hub+side,4*next+2+side,Stay::Pickup);
        }
        const size_t a=std::clamp(size_t(body.bulkhead*last+.5f),size_t(1),last-2);
        const size_t b=std::clamp(size_t(body.back*last+.5f),a+1,last-1);
        add(4*a+side,4*(a+1)+2+side,Stay::Pillar);
        add(4*b+side,4*(b-1)+2+side,Stay::Pillar);
        if (body.model.empty()) continue;
        const Frame f=frame(body);
        const size_t other=1-side;
        // Diagonals across each bulkhead and between the two tower
        // pickups transmit an offset blow to the far sill.
        for (size_t s:{a,b}) add(4*s+side,4*s+2+other,Stay::Firewall,f.bulkhead);
        for (size_t s:{size_t(1),last-1})
            add(4*s+side+2,4*(s==1 ? 2:last-2)+other,Stay::Tower,f.tower);
        // Ladder rails extend under the load bed, a tunnel braces the
        // passenger cell diagonally. An open cockpit has no roof web.
        if (f.ladder) {
            for (size_t s=1;s+2<last;s+=2)
                add(4*s+side,4*(s+2)+side,Stay::Tunnel,f.tunnel);
        } else add(4*a+side,4*b+other,Stay::Tunnel,f.tunnel);
        add(4*a+side+2,4*b+other+2,Stay::Roof,f.roof);
        for (size_t s=a;s<b;++s)
            add(4*s+side+2,4*(s+1)+side,Stay::Door,f.door);
    }
    return out;
}
} // namespace car_structure
