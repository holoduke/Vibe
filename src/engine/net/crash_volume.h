#pragma once
#include "engine/car_crash.h"
#include "engine/net/net_state.h"
#include <glm/gtc/quaternion.hpp>

namespace vibe::net {

struct CrashGeometry {
    float mass=0, width=0, length=0, middle=0, bottom=0, top=0; // half extents and local heights
    float centre_y=0, centre_z=0;
    float radius() const {
        return glm::length(glm::vec3(width,std::max(std::abs(bottom),std::abs(top)),length+std::abs(middle)));
    }
};

// Oriented body bounds at a measured instant. Use projections on both
// bodies' faces and their edge cross products, including the vertical axis
// of a car that has rolled onto its side.
struct CrashVolume {
    glm::mat3 basis;
    glm::vec3 centre, half;
    CrashVolume(const CarState& s,const CrashGeometry& g) {
        basis=glm::mat3_cast(glm::quat(s.q[3],s.q[0],s.q[1],s.q[2]));
        half={g.width,.5f*(g.top-g.bottom),g.length};
        centre=glm::vec3(s.p[0],s.p[1],s.p[2])+basis[1]*(.5f*(g.top+g.bottom))+basis[2]*g.middle;
    }
    float reach(glm::vec3 axis) const {
        return glm::dot(half,glm::abs(glm::transpose(basis)*axis));
    }
    car_crash::Box outline() const {
        glm::vec2 z(basis[2].x,basis[2].z);
        z=glm::dot(z,z)<.0001f ? glm::vec2(0,1):glm::normalize(z);
        const glm::vec2 x(z.y,-z.x);
        return {{centre.x,centre.z},x,z,reach({x.x,0,x.y}),reach({z.x,0,z.y})};
    }

    // Linear motion is continuous along every axis. For turning cars
    // interpolate the two projected radii over short angular intervals.
    static float interval(const CrashVolume& a,const CrashVolume& b,
                          const CrashVolume& endA,const CrashVolume& endB) {
        float first=0,last=1;
        const auto start=b.centre-a.centre, finish=endB.centre-endA.centre;
        auto clip=[&](float lo,float hi) {
            if (lo>0 && hi>0) return false;
            if (lo>0) first=std::max(first,lo/(lo-hi));
            else if (hi>0) last=std::min(last,lo/(lo-hi));
            return first<=last;
        };
        auto overlaps=[&](glm::vec3 axis) {
            if (glm::dot(axis,axis)<1.e-9f) return true;
            const float p=glm::dot(start,axis), q=glm::dot(finish,axis);
            const float r=a.reach(axis)+b.reach(axis), s=endA.reach(axis)+endB.reach(axis);
            return clip(p-r,q-s) && clip(-p-r,-q-s);
        };
        for (int i=0;i<3;++i) {
            if (!overlaps(a.basis[i]) || !overlaps(b.basis[i])) return -1;
        }
        for (int i=0;i<3;++i) for (int j=0;j<3;++j)
            if (!overlaps(glm::cross(a.basis[i],b.basis[j]))) return -1;
        return first;
    }

    static float sweep(const CarState& a0,const CarState& a1,const CrashGeometry& a,
                       const CarState& b0,const CarState& b1,const CrashGeometry& b) {
        auto divisions=[](const CarState& x,const CarState& y) {
            float dot=0;
            for (int k=0;k<4;++k) dot+=x.q[k]*y.q[k];
            // Half-angle chord. Subdivide only above roughly three degrees.
            return std::clamp(int(1+40.f*std::sqrt(std::max(0.f,2.f-2.f*std::abs(dot)))),1,16);
        };
        const int steps=std::max(divisions(a0,a1),divisions(b0,b1));
        CrashVolume A(a0,a),B(b0,b);
        for (int i=0;i<steps;++i) {
            const float t=float(i+1)/steps;
            const CrashVolume nextA(i+1==steps ? a1:mix_car(a0,a1,t,0),a);
            const CrashVolume nextB(i+1==steps ? b1:mix_car(b0,b1,t,0),b);
            const float enter=interval(A,B,nextA,nextB);
            if (enter>=0) return (float(i)+enter)/steps;
            A=nextA; B=nextB;
        }
        return -1;
    }
};
} // namespace vibe::net
