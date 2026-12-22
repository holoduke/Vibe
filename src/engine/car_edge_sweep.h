#pragma once

#include <algorithm>
#include <cmath>
#include <iterator>
#include <glm/glm.hpp>

namespace vibe::car_edge {

// Project a deformed shell into the road plane. Each monotone chain
// supplies the normals of its supporting edges, including chords across
// recessed pillars. Return early if the caller finds a separating axis.
template<class Test>
bool outline_axes(const glm::vec3* x,size_t nodes,glm::vec3 u,glm::vec3 v,Test test) {
    glm::vec2 p[32],chain[32];
    if (nodes<2 || nodes>std::size(p)) return true;
    for (size_t i=0;i<nodes;++i) {
        p[i]={glm::dot(x[i],u),glm::dot(x[i],v)};
        if (!std::isfinite(p[i].x) || !std::isfinite(p[i].y)) return true;
    }
    std::sort(p,p+nodes,[](auto a,auto b) {
        return a.x<b.x || (a.x==b.x && a.y<b.y);
    });
    for (bool reverse : {false,true}) {
        size_t used=0;
        for (size_t i=0;i<nodes;++i) {
            const auto q=p[reverse ? nodes-1-i:i];
            while (used>1) {
                const auto a=chain[used-1]-chain[used-2],b=q-chain[used-1];
                if (a.x*b.y>a.y*b.x) break;
                --used;
            }
            chain[used++]=q;
        }
        for (size_t i=1;i<used;++i) {
            const auto edge=chain[i]-chain[i-1];
            const float length2=glm::dot(edge,edge);
            if (length2>1.e-10f && !test((u*edge.y-v*edge.x)/std::sqrt(length2))) return false;
        }
    }
    return true;
}

// Bounds of the moving rails in one microstep. Reject whole edges of
// the other shell before looking for a crossing. Preserve enumeration
// order because equal-time crossings must choose the same pair.
class SweptRails {
    struct Bound {
        glm::vec3 lo, hi;
        size_t i, j;
    };
    Bound rails_[60]; // 4 transverse edges per station + 4 per gap, up to 8 stations
    const glm::vec3 *before_, *after_;
    size_t nodes_, used_ = 0;
    glm::vec3 lo_, hi_;

    template<class Visit>
    void enumerate(Visit visit) const {
        auto edge = [&](size_t i, size_t j) {
            visit(Bound{glm::min(glm::min(after_[i],after_[j]),glm::min(before_[i],before_[j])),
                        glm::max(glm::max(after_[i],after_[j]),glm::max(before_[i],before_[j])),i,j});
        };
        for (size_t i=0; i<nodes_; ++i) {
            if (!(i&1)) edge(i,i+1);
            if (!(i&2)) edge(i,i+2);
            if (i+4<nodes_) edge(i,i+4);
        }
    }
public:
    SweptRails(const glm::vec3* before, const glm::vec3* after, size_t nodes)
        : before_(before), after_(after), nodes_(nodes) {
        if (nodes % 4) nodes_ = 0;
        if (!nodes_ || nodes_ > 32) return;
        lo_ = hi_ = after[0];
        enumerate([&](const Bound& b) {
            lo_ = glm::min(lo_,b.lo);
            hi_ = glm::max(hi_,b.hi);
            rails_[used_++] = b;
        });
    }

    template<class Visit>
    void overlaps(glm::vec3 lo, glm::vec3 hi, Visit visit) const {
        auto check = [&](const Bound& b) {
            if (glm::any(glm::lessThan(b.hi,lo)) || glm::any(glm::greaterThan(b.lo,hi))) return;
            visit(b.i,b.j);
        };
        // Larger custom shells use the same test without a fixed storage limit.
        if (!used_) return enumerate(check);
        if (glm::any(glm::lessThan(hi_,lo)) || glm::any(glm::greaterThan(lo_,hi))) return;
        for (size_t i=0; i<used_; ++i) check(rails_[i]);
    }
};

// Where a rolling shell meets a second shell the deepest point can
// be at a projected edge crossing, between all the surface rays. Clip
// each triangle edge to the contact band before comparing the two sets.
struct ProjectedEdges {
    struct Edge { size_t i,j; glm::vec3 a,d; };
    Edge edge[90]; // triangulated closed shell with 32 vertices
    int count=0;
    void build(const glm::vec3* x,size_t nodes,glm::vec3 shift,glm::vec3 u,glm::vec3 v,glm::vec3 n,float near) {
        count=0;
        if (nodes<8 || nodes>32 || nodes%4) return;
        glm::vec3 p[32];
        for (size_t i=0;i<nodes;++i) {
            const auto q=x[i]+shift;
            p[i]={glm::dot(q,u),glm::dot(q,v),glm::dot(q,n)};
        }
        auto add=[&](size_t i,size_t j) {
            if (std::max(p[i].z,p[j].z)<near-.003f) return;
            edge[count++]={i,j,p[i],p[j]-p[i]};
        };
        for (size_t i=0;i<nodes;i+=4) {
            add(i,i+1); add(i+2,i+3); add(i,i+2); add(i+1,i+3);
            if (i==0 || i+4==nodes) add(i,i+3);
            if (i+4==nodes) break;
            for (size_t j=i;j<i+4;++j) add(j,j+4);
            add(i,i+6); add(i+1,i+7); add(i,i+5); add(i+2,i+7);
        }
    }
    template<class Visit>
    void deepest(const ProjectedEdges& b,float minimum,Visit&& record) const {
        auto cross=[](glm::vec3 a,glm::vec3 b){return a.x*b.y-a.y*b.x;};
        for (int i=0;i<count;++i) {
            const auto& e=edge[i];
            for (int j=0;j<b.count;++j) {
                const auto& f=b.edge[j];
                const float det=cross(e.d,f.d);
                if (std::abs(det)<1e-7f) continue;
                const auto r=f.a-e.a;
                const float t=cross(r,f.d)/det;
                if (t<0 || t>1) continue;
                const float s=cross(r,e.d)/det;
                if (s<0 || s>1) continue;
                const auto p=e.a+t*e.d,q=f.a+s*f.d;
                if (p.z+q.z<=minimum) continue;
                minimum=p.z+q.z;
                record(e,f,t,s,p,q);
            }
        }
    }
};

struct Sweep {
    glm::vec3 a0, b0, a1, b1;  // segment endpoints at the start and end of the microstep
};
struct Hit {
    float time = 2.f, r = 0.f, s = 0.f;
};

// Used only when the contact grid missed both cages and the swept boxes
// overlap. Each edge can rotate and shorten independently. The signed
// volume between the edges is cubic, so equal signs at the two ends of a
// step do not rule out a crossing. Split at the extrema before bisecting.
inline Hit first_crossing(const Sweep& a, const Sweep& b, float until = 1.f) {
    const glm::dvec3 e = glm::dvec3(a.b0) - glm::dvec3(a.a0);
    const glm::dvec3 f = glm::dvec3(b.b0) - glm::dvec3(b.a0);
    const glm::dvec3 d = glm::dvec3(b.a0) - glm::dvec3(a.a0);
    const glm::dvec3 de = glm::dvec3(a.b1) - glm::dvec3(a.a1) - e;
    const glm::dvec3 df = glm::dvec3(b.b1) - glm::dvec3(b.a1) - f;
    const glm::dvec3 dd = glm::dvec3(b.a1) - glm::dvec3(a.a1) - d;
    const auto g0 = glm::cross(e,f), g1 = glm::cross(de,f) + glm::cross(e,df), g2 = glm::cross(de,df);
    const double c0 = glm::dot(d,g0), c1 = glm::dot(dd,g0) + glm::dot(d,g1);
    const double c2 = glm::dot(dd,g1) + glm::dot(d,g2), c3 = glm::dot(dd,g2);
    const auto volume = [&](double t) { return ((c3*t + c2)*t + c1)*t + c0; };
    if (std::abs(c1) + std::abs(c2) + std::abs(c3) < 1.e-12) return {};

    const double end = std::min(1.f, until);
    double cut[4]{};
    int count = 1;
    const auto split = [&](double t) { if (t > 0 && t < end) cut[count++] = t; };
    const double disc = c2*c2 - 3*c3*c1;
    if (disc > 0) {
        const double q = -c2 - std::copysign(std::sqrt(disc), c2);
        if (c3 != 0) split(q / (3*c3));
        split(c1 / q);
        if (count == 3 && cut[1] > cut[2]) std::swap(cut[1],cut[2]);
    }
    cut[count++] = end;
    for (int i = 1; i < count; ++i) {
        double lo = cut[i-1], hi = cut[i];
        const double left = volume(lo), right = volume(hi);
        if (left * right > 0) continue;
        if (left == 0) hi = lo;
        else if (right == 0) lo = hi;
        else for (int j = 0; j < 24; ++j) {
            const double mid = .5*(lo+hi);
            if ((volume(mid) > 0) == (left > 0)) lo = mid;
            else hi = mid;
        }
        // An earlier root may intersect only the extensions of the
        // segments. Keep searching until both material coordinates fit.
        const double t = .5*(lo+hi);
        const auto x = e + de*t, y = f + df*t, z = d + dd*t, normal = glm::cross(x,y);
        const double den = glm::dot(normal,normal);
        if (den < 1.e-8) continue;
        const double r = glm::dot(glm::cross(z,y),normal) / den;
        const double s = glm::dot(glm::cross(z,x),normal) / den;
        if (r >= 0 && r <= 1 && s >= 0 && s <= 1) return {float(t),float(r),float(s)};
    }
    return {};
}

}  // namespace vibe::car_edge
