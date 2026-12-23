#pragma once

#include "engine/physics_types.h"
#include <glm/glm.hpp>
#include <algorithm>
#include <cmath>

namespace vibe::structure_impact {

struct Mark {
    glm::vec3 centre{}, along{}, normal{}, across{};
    ObstacleMaterial material = ObstacleMaterial::Concrete;
    float strength = 0.f, crush = 0.f;
};

// The solver can report dozens of simultaneous touches across a bumper.
// Keep one patch per step and follow it along the face while the car slides.
struct Trail {
    glm::vec3 last{}, outward{};
    ObstacleMaterial material = ObstacleMaterial::Concrete;
    float age = 1.f;
    const void* owner = nullptr;

    void tick(float dt, const void* car) {
        age = car == owner ? std::min(age + dt, 1.f) : 1.f;
        owner = car;
    }

    template<class Contacts>
    bool sample(const Contacts& hits, float mass, Mark& mark) {
        const float scale = std::sqrt(std::clamp(mass, 400.f, 5000.f) / 1450.f);
        float best = 0.f;
        glm::vec3 point{}, face{};
        for (const auto& c : hits) {
            if (c.other_car || std::abs(c.normal.y) > .52f || glm::dot(c.normal,c.normal) < .8f) continue;
            const float hit = c.fresh ? glm::smoothstep(3.f, 19.f, c.closing * scale) : 0.f;
            const float slide = glm::smoothstep(3.5f, 20.f, c.slide);
            if (hit < .025f && slide < .04f) continue;
            const auto n = -glm::normalize(c.normal);
            const auto along = glm::normalize(glm::cross(glm::vec3(0,1,0),n));
            const auto across = glm::cross(n,along);
            const auto d = c.point - last;
            const float travel = glm::dot(d,along);
            const bool same = age < .14f && c.material == material && glm::dot(n,outward) > .94f &&
                std::abs(glm::dot(d,n)) < .20f && std::abs(glm::dot(d,across)) < .26f;
            if (same && std::abs(travel) < .44f) continue;
            const bool follow = same && std::abs(travel) < 2.4f && slide > .04f;
            const float score = hit + .48f * slide + (follow ? .12f : 0.f);
            if (score <= best) continue;
            best = score;
            point = c.point;
            face = n;
            mark.material = c.material;
            mark.centre = follow ? .5f * (point + last) : point;
            const float radius = .22f + .46f * hit + .18f * slide;
            mark.along = along * (follow ? .5f * std::abs(travel) + .13f : radius);
            mark.normal = n * (.18f + .13f * hit);
            mark.across = across * (.085f + .27f * hit + .05f * slide);
            mark.strength = std::clamp(.19f + .78f * hit + .53f * slide, 0.f, 1.f);
            mark.crush = hit;
        }
        if (best <= 0.f) return false;
        last = point;
        outward = face;
        material = mark.material;
        age = 0.f;
        return true;
    }
};


// Test the car footprint against the projection of a fallen box, using
// both car axes and the normals of the projected edges. The closest hit
// across all boxes wins. Ignore sections above or below the vehicle.
struct Sweep {
    glm::vec3 centre, right, forward;
    float width, length, bottom, top; // half width and half length
    glm::vec3 travel;
    float time=2.f;
    glm::vec3 normal{}, point{};

    void test(const glm::mat4& xf,const PhysStaticBox& box) {
        const glm::mat3 basis(xf);
        const auto inv=glm::transpose(basis);
        const auto p=glm::vec3(xf[3])+basis*box.center;
        const auto h=box.half_extents;
        const float y=glm::dot(glm::abs(inv[1]),h);
        if (p.y-y>top || p.y+y<bottom) return;
        const auto d=p-centre;
        float enter=-1.e6f, leave=1.f, nearest=-1.e6f;
        glm::vec3 approach{}, face{};
        auto overlaps=[&](glm::vec3 axis) {
            const float dist=glm::dot(d,axis);
            const float reach=width*std::abs(glm::dot(right,axis))+
                              length*std::abs(glm::dot(forward,axis))+
                              glm::dot(h,glm::abs(inv*axis))+.035f;
            const float gap=std::abs(dist)-reach;
            if (gap>nearest) {
                nearest=gap;
                face=dist<0 ? -axis:axis;
            }
            const float speed=glm::dot(travel,axis);
            if (std::abs(speed)<1.e-6f) return gap<=0;
            const float a=dist/speed, b=reach/std::abs(speed);
            if (a-b>enter) {
                enter=a-b;
                approach=speed<0 ? -axis:axis;
            }
            leave=std::min(leave,a+b);
            return leave>=std::max(enter,0.f);
        };
        if (!overlaps(right) || !overlaps(forward)) return;
        for (int i=0;i<3;++i) {
            const glm::vec3 axis(-basis[i].z,0,basis[i].x);
            const float len=glm::length(axis);
            if (len>1.e-4f && !overlaps(axis/len)) return;
        }
        const float t=std::max(0.f,enter);
        const glm::vec3 n=enter<0 ? face:approach;
        if (t>=time || glm::dot(n,travel)<=0) return;
        time=t;
        normal=n;
        const auto q=d+basis*glm::clamp(inv*(t*travel-d),-h,h)-t*travel;
        point=centre+right*std::clamp(glm::dot(q,right),-width,width)
                    +forward*std::clamp(glm::dot(q,forward),-length,length);
        point.y=std::clamp(p.y,bottom,top);
    }
};
} // namespace vibe::structure_impact
